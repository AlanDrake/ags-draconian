using AGS.Editor.Utils;
using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// The sprite store of the MCP server's tools over the editor's native sprite set (NativeProxy) and its
    /// import (SpriteTools), called as the sprite manager calls them; nothing of theirs is changed. Pixels are
    /// kept as a copy of the sprite's image (GetSpriteBitmap), and a picture is drawn by SpriteSheetPicture.
    /// </summary>
    public sealed class EditorSpriteStore : ISpriteStore
    {
        private readonly NativeProxy _native;
        private readonly AGSEditor _editor;

        /// <summary>
        /// The store over the library and the editor (its game, and its check of a sprite's delete). SpriteTools,
        /// which Import and Replace call, reaches the library and the game through the editor's own
        /// (Factory.NativeProxy, Factory.AGSEditor.CurrentGame).
        /// </summary>
        public EditorSpriteStore(NativeProxy native, AGSEditor editor)
        {
            _native = native;
            _editor = editor;
        }

        // What AGSEditor.DeleteSprite refuses the sprite for
        public string Uses(int number)
        {
            return _editor.SpriteDeletionRefusal(number);
        }

        /// <summary>
        /// A sprite's image, which the store owns until it is disposed.
        /// </summary>
        public sealed class KeptPixels : ISpritePixels
        {
            public Bitmap Image { get; internal set; }

            public void Dispose()
            {
                if (Image != null)
                {
                    Image.Dispose();
                    Image = null;
                }
            }
        }

        public Size ImageSize(string file)
        {
            using (Bitmap image = LoadImage(file))
            {
                return image.Size;
            }
        }

        // The file's first image, or an AGSEditorException that says why there is none
        private static Bitmap LoadImage(string file)
        {
            Bitmap image;
            try
            {
                image = SpriteTools.LoadFirstImageFromFile(file);
            }
            catch (AGS.Types.InvalidDataException ex)
            {
                throw new AGSEditorException(ex.Message + ": no picture file that the editor reads.");
            }
            if (image == null)
            {
                throw new AGSEditorException("The file " + file + " holds no image.");
            }
            return image;
        }

        private static void CheckInside(string file, Bitmap image, Rectangle rect)
        {
            if (rect.Width < 1 || rect.Height < 1 || !SpriteSheet.SelectionFitsWithinBounds(rect, image.Size))
            {
                throw new AGSEditorException("The rectangle {x " + rect.X + ", y " + rect.Y + ", width " + rect.Width + ", height " +
                    rect.Height + "} is not inside " + file + " (" + image.Width + " x " + image.Height + ").");
            }
        }

        // The options of the import dialog: a rectangle less than the whole image is a tile of a sheet, as the dialog
        // stores a sheet's cell (the sprite's source is read again from it)
        private static SpriteImportOptions Options(SpriteImportOptions options, Bitmap image, Rectangle rect)
        {
            return new SpriteImportOptions(options, rect, rect != new Rectangle(Point.Empty, image.Size));
        }

        // As the import dialog imports a file's first image (SpriteImportWindow: SpriteTools.ImportNewSprites with its
        // defaults, the colors remapped to the game's palette where an 8-bit sprite is made), one rectangle at a time
        public IList<Sprite> Import(SpriteFolder folder, string file, IList<Rectangle> rects, SpriteImportTransparency transparency)
        {
            int frames;
            Color[] palette;
            var made = new List<Sprite>();
            using (Bitmap image = LoadImage(file))
            {
                foreach (Rectangle rect in rects)
                {
                    CheckInside(file, image, rect);
                }
                SpriteTools.GetMultiFrameFileInfo(file, out frames, out palette);
                var options = new SpriteImportOptions(SpriteImportColorDepth.GameDefault, true, false, transparency, 0, file, 0);
                try
                {
                    foreach (Rectangle rect in rects)
                    {
                        int count = folder.Sprites.Count;
                        using (Bitmap part = image.Clone(rect, image.PixelFormat))
                        {
                            SpriteTools.ImportNewSprite(folder, part, Options(options, image, rect), palette);
                        }
                        made.AddRange(folder.Sprites.Skip(count));
                    }
                }
                catch (Exception ex)
                {
                    foreach (Sprite sprite in Enumerable.Reverse(made))
                    {
                        folder.Sprites.Remove(sprite);
                        _native.DeleteSprite(sprite);
                    }
                    // The library refuses with an AGSEditorException; a slot that it could not give is a null sprite
                    throw ex as AGSEditorException ?? new AGSEditorException("The import of " + file + " failed after " + made.Count +
                        " of " + rects.Count + " sprites, which were taken back: " + ex.Message, ex);
                }
            }
            return made;
        }

        // As the replace dialog replaces a sprite from a file's first image (SpriteImportWindow: SpriteTools.ReplaceSprites
        // with the sprite's own import settings as its defaults)
        public void Replace(Sprite sprite, string file, Rectangle rect, SpriteImportTransparency transparency)
        {
            using (Bitmap image = LoadImage(file))
            {
                CheckInside(file, image, rect);
                var options = new SpriteImportOptions(sprite.ImportColorDepth, sprite.RemapToGamePalette, sprite.RemapToRoomPalette,
                    transparency, sprite.TransparentColorIndex, file, 0);
                using (Bitmap part = image.Clone(rect, image.PixelFormat))
                {
                    SpriteTools.ReplaceSprite(sprite, part, Options(options, image, rect));
                }
            }
        }

        public ISpritePixels Keep(int number)
        {
            if (!_native.DoesSpriteExist(number))
            {
                throw new AGSEditorException("The sprite file has no sprite " + number + ".");
            }
            return new KeptPixels { Image = _native.GetSpriteBitmap(number) };
        }

        // The kept image into the slot with options that change no pixel: no transparency applied, no remap, the
        // sprite's alpha, and an 8-bit sprite of a game of more colors kept at 8 bits (the game's depth otherwise)
        public void Put(Sprite sprite, ISpritePixels pixels)
        {
            Bitmap image = ((KeptPixels)pixels).Image;
            if (image == null)
            {
                throw new ObjectDisposedException("pixels", "The pixels of sprite " + sprite.Number + " were let go.");
            }
            SpriteImportColorDepth depth = sprite.ColorDepth == 8 && _editor.CurrentGame.Settings.ColorDepth != GameColorDepth.Palette ?
                SpriteImportColorDepth.Indexed8Bit : SpriteImportColorDepth.GameDefault;
            _native.ReplaceSpriteWithBitmap(sprite, image, depth, SpriteImportTransparency.LeaveAsIs, 0, false, false, sprite.AlphaChannel);
        }

        public void Remove(Sprite sprite)
        {
            _native.DeleteSprite(sprite);
        }

        public bool Modified
        {
            get { return _native.AreSpritesModified; }
        }

        public int MaxSprites
        {
            get { return (int)_native.GetNativeConstant("MAX_STATIC_SPRITES"); }
        }

        // A number that the sprite set does not have is an empty cell (the set would give sprite 0 for it)
        public SpritePicture Picture(IList<int> numbers, int scale, int page)
        {
            return SpriteSheetPicture.Compose(numbers,
                n => _native.DoesSpriteExist(n) ? new Size(_native.GetSpriteWidth(n), _native.GetSpriteHeight(n)) : Size.Empty,
                n => _native.DoesSpriteExist(n) ? _native.GetSpriteBitmap(n) : null,
                scale, page);
        }
    }
}
