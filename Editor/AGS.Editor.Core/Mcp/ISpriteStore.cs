using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;

namespace AGS.Editor
{
    /// <summary>
    /// A sprite's pixels as the store keeps them (the editor: an image of its own, a copy of the sprite's),
    /// for a command that puts them back later (undo, redo). Disposing lets them go.
    /// </summary>
    public interface ISpritePixels : IDisposable
    {
    }

    /// <summary>
    /// The sprites' pixels as the program that holds the project keeps them (the editor: the native sprite
    /// set, which a save writes into acsprset.spr): what the MCP server's sprite tools and their commands
    /// read and change there. The model's sprites (Game.RootSpriteFolder) are the caller's; a member that
    /// makes or changes a sprite gives the model's Sprite the values the editor's own import gives it. A
    /// member that cannot do what it is asked throws an AGSEditorException whose message says why, in words
    /// that a client can act on, and changes nothing.
    /// </summary>
    public interface ISpriteStore
    {
        /// <summary>
        /// The size of the first image of a picture file, as the editor's import reads it. Throws when the
        /// file cannot be read or holds no picture the editor reads.
        /// </summary>
        Size ImageSize(string file);

        /// <summary>
        /// Makes a sprite of each rectangle of the file's first image, in the rectangles' order, each with the
        /// lowest free number, into the folder, as the editor's import does with the transparency given;
        /// returns the sprites made. Throws when the file cannot be read, when a rectangle is not inside the
        /// image, or when there are no free numbers left for all of them; the sprites made before a failure
        /// are taken back.
        /// </summary>
        IList<Sprite> Import(SpriteFolder folder, string file, IList<Rectangle> rects, SpriteImportTransparency transparency);

        /// <summary>
        /// Replaces the sprite's pixels with the rectangle of the file's first image, as the editor's replace
        /// does with the transparency given, the sprite's size and import settings with them. Throws when the
        /// file cannot be read or the rectangle is not inside the image.
        /// </summary>
        void Replace(Sprite sprite, string file, Rectangle rect, SpriteImportTransparency transparency);

        /// <summary>
        /// A copy of the pixels of the sprite of the number, which the caller disposes. Throws when the
        /// store has no sprite of that number.
        /// </summary>
        ISpritePixels Keep(int number);

        /// <summary>
        /// Puts pixels that Keep gave into the sprite's slot as they are (no transparency applied), which
        /// makes the sprite exist when it did not. Throws when the pixels were disposed.
        /// </summary>
        void Put(Sprite sprite, ISpritePixels pixels);

        /// <summary>
        /// Deletes the sprite's pixels from the store: its slot is free. The model's sprite stays the
        /// caller's to remove.
        /// </summary>
        void Remove(Sprite sprite);

        /// <summary>
        /// What keeps the sprite of the number from being deleted, as the editor's own delete refuses it (the
        /// views, cursors, inventory items, GUIs and the rest that use it, or an editor component, such as the
        /// room open in its editor): a text that a client can read, one use a line; null or empty when nothing
        /// does.
        /// </summary>
        string Uses(int number);

        /// <summary>
        /// Whether the sprites changed since the sprite file was loaded or saved: the next save writes the
        /// sprite file. An undo back to the save does not clear it; only a save does.
        /// </summary>
        bool Modified { get; }

        /// <summary>
        /// The number of sprite slots: a sprite's number is below it.
        /// </summary>
        int MaxSprites { get; }

        /// <summary>
        /// A picture of the sprites of the numbers, in their order, as a PNG of one page of a sheet
        /// (SpritePicture): a scale of 0 chooses one, a page counts from 1. Throws when the page is past the
        /// last one.
        /// </summary>
        SpritePicture Picture(IList<int> numbers, int scale, int page);
    }

    /// <summary>
    /// One page of a sheet of sprites (ISpriteStore.Picture) and what its legend says: the cells run left to
    /// right, top to bottom, Columns to a row, each with the sprite's number above the sprite (a sheet of one
    /// sprite has none), the sprite over a checker of two grays where its pixels are transparent.
    /// </summary>
    public sealed class SpritePicture
    {
        /// <summary>
        /// The PNG's bytes: every pixel opaque.
        /// </summary>
        public byte[] Png;
        public int Width;
        public int Height;
        /// <summary>
        /// The page, from 1, and the number of pages; a page after this one may be split when it is drawn
        /// (the byte limit), so that Pages can grow on a later page.
        /// </summary>
        public int Page;
        public int Pages;
        /// <summary>
        /// The scale of the sprites drawn at their size, in whole pixels.
        /// </summary>
        public int Scale;
        public int Columns;
        /// <summary>
        /// The numbers on this page, row by row (Columns to a row).
        /// </summary>
        public IList<int> Numbers = new int[0];
        /// <summary>
        /// The count of all the numbers asked for, on every page.
        /// </summary>
        public int Count;
        /// <summary>
        /// The sprites of this page drawn smaller than the scale, each with its divisor: a sprite larger
        /// than the page's cell, drawn at its size times the scale divided by the divisor.
        /// </summary>
        public IDictionary<int, int> Shrunk = new Dictionary<int, int>();
    }
}
