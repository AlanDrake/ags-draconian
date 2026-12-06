using AGS.Editor.Utils;
using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;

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

        public EditorSpriteStore(NativeProxy native)
        {
            _native = native;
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
            try
            {
                using (Bitmap image = SpriteTools.LoadFirstImageFromFile(file))
                {
                    if (image == null)
                    {
                        throw new AGSEditorException("The file " + file + " holds no image.");
                    }
                    return image.Size;
                }
            }
            catch (AGS.Types.InvalidDataException ex)
            {
                throw new AGSEditorException(ex.Message + ": no picture file that the editor reads.");
            }
        }

        public IList<Sprite> Import(SpriteFolder folder, string file, IList<Rectangle> rects, SpriteImportTransparency transparency)
        {
            // cut 4: SpriteTools.ImportNewSprite(folder, bmp, options) per rectangle, the made ones taken back on a failure
            throw new NotImplementedException();
        }

        public void Replace(Sprite sprite, string file, Rectangle rect, SpriteImportTransparency transparency)
        {
            // cut 4: SpriteTools.ReplaceSprite(sprite, bmp, options)
            throw new NotImplementedException();
        }

        public ISpritePixels Keep(int number)
        {
            if (!_native.DoesSpriteExist(number))
            {
                throw new AGSEditorException("The sprite file has no sprite " + number + ".");
            }
            return new KeptPixels { Image = _native.GetSpriteBitmap(number) };
        }

        public void Put(Sprite sprite, ISpritePixels pixels)
        {
            // cut 4: NativeProxy.ReplaceSpriteWithBitmap with LeaveAsIs, the sprite's depth and alpha as kept
            throw new NotImplementedException();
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
