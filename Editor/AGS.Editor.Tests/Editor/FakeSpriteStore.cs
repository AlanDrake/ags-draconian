using AGS.Types;
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;

namespace AGS.Editor
{
    /// <summary>
    /// A sprite store of the tests (ISpriteStore) over the game's model: the "pixels" of a number are a tag that
    /// says where they came from ("sprite 3" for a sprite of the game the store has not changed, "hero.png
    /// 0,0,16,16" for an import or a replace); a picture file is a name with a size (Images). An import makes
    /// sprites with the lowest free number from 1 and adds them to the folder; a change sets Modified. Each call
    /// is recorded (Calls: the member's name, then its arguments), and FailNext makes the next call of a member,
    /// or the one after those it lets pass, throw an AGSEditorException without a change. A picture is drawn by SpriteSheetPicture with a sprite of
    /// one color per number at the model's size.
    /// </summary>
    internal sealed class FakeSpriteStore : ISpriteStore
    {
        private readonly Func<Game> _game;
        private readonly Dictionary<string, string> _failures = new Dictionary<string, string>();
        private readonly Dictionary<string, int> _passing = new Dictionary<string, int>();

        // The pixels that the store made or put, by number
        public readonly Dictionary<int, string> Pixels = new Dictionary<int, string>();
        public readonly HashSet<int> Removed = new HashSet<int>();
        public readonly Dictionary<string, Size> Images = new Dictionary<string, Size>(StringComparer.OrdinalIgnoreCase);
        public readonly List<string> Calls = new List<string>();
        public int Max = 90000;

        public FakeSpriteStore(Func<Game> game)
        {
            _game = game;
        }

        public sealed class TaggedPixels : ISpritePixels
        {
            public string Tag;
            public bool Disposed;

            public void Dispose()
            {
                Disposed = true;
            }
        }

        public bool Modified { get; set; }

        public int MaxSprites
        {
            get { return Max; }
        }

        // The call of the member after the passing ones throws
        public void FailNext(string member, string message, int passing = 0)
        {
            _failures[member] = message;
            _passing[member] = passing;
        }

        // The tag of the number's pixels, null where there are none
        public string PixelsOf(int number)
        {
            string tag;
            if (Removed.Contains(number))
            {
                return null;
            }
            if (Pixels.TryGetValue(number, out tag))
            {
                return tag;
            }
            return _game().RootSpriteFolder.FindSpriteByID(number, true) != null ? "sprite " + number : null;
        }

        private void Record(string member, params object[] arguments)
        {
            Calls.Add(string.Join(" ", new object[] { member }.Concat(arguments)));
            string message;
            if (_failures.TryGetValue(member, out message) && _passing[member]-- == 0)
            {
                _failures.Remove(member);
                throw new AGSEditorException(message);
            }
        }

        private Size ImageOf(string file)
        {
            Size size;
            if (!Images.TryGetValue(file, out size))
            {
                throw new AGSEditorException("Unable to load image data from '" + file + "': no picture file that the editor reads.");
            }
            return size;
        }

        private static string Tag(string file, Rectangle rect)
        {
            return file + " " + rect.X + "," + rect.Y + "," + rect.Width + "," + rect.Height;
        }

        private static void CheckInside(string file, Size image, Rectangle rect)
        {
            if (!new Rectangle(Point.Empty, image).Contains(rect) || rect.Width < 1 || rect.Height < 1)
            {
                throw new AGSEditorException("The rectangle " + rect + " is not inside " + file + ".");
            }
        }

        public Size ImageSize(string file)
        {
            Record("ImageSize", file);
            return ImageOf(file);
        }

        public IList<Sprite> Import(SpriteFolder folder, string file, IList<Rectangle> rects, SpriteImportTransparency transparency)
        {
            Record("Import", folder.Name, file, string.Join(" ", rects.Select(r => r.X + "," + r.Y + "," + r.Width + "," + r.Height)), transparency);
            Size image = ImageOf(file);
            foreach (Rectangle rect in rects)
            {
                CheckInside(file, image, rect);
            }
            var made = new List<Sprite>();
            int number = 1;
            foreach (Rectangle rect in rects)
            {
                while (number < Max && PixelsOf(number) != null)
                {
                    number++;
                }
                if (number >= Max)
                {
                    throw new AGSEditorException("No free sprite numbers are left.");
                }
                var sprite = new Sprite(number, rect.Width, rect.Height, 32, false);
                Pixels[number] = Tag(file, rect);
                Removed.Remove(number);
                folder.Sprites.Add(sprite);
                made.Add(sprite);
            }
            Modified = true;
            return made;
        }

        public void Replace(Sprite sprite, string file, Rectangle rect, SpriteImportTransparency transparency)
        {
            Record("Replace", sprite.Number, file, rect.X + "," + rect.Y + "," + rect.Width + "," + rect.Height, transparency);
            CheckInside(file, ImageOf(file), rect);
            Pixels[sprite.Number] = Tag(file, rect);
            sprite.Width = rect.Width;
            sprite.Height = rect.Height;
            Modified = true;
        }

        public ISpritePixels Keep(int number)
        {
            Record("Keep", number);
            string tag = PixelsOf(number);
            if (tag == null)
            {
                throw new AGSEditorException("The sprite file has no sprite " + number + ".");
            }
            return new TaggedPixels { Tag = tag };
        }

        public void Put(Sprite sprite, ISpritePixels pixels)
        {
            Record("Put", sprite.Number, ((TaggedPixels)pixels).Tag);
            if (((TaggedPixels)pixels).Disposed)
            {
                throw new ObjectDisposedException("pixels");
            }
            Pixels[sprite.Number] = ((TaggedPixels)pixels).Tag;
            Removed.Remove(sprite.Number);
            Modified = true;
            // What the editor's put writes into the model from the pixels (ReplaceSpriteWithBitmap): no room of the palette,
            // the depth of the slot (32 here)
            sprite.ColorsLockedToRoom = null;
            sprite.ColorDepth = 32;
        }

        public void Remove(Sprite sprite)
        {
            Record("Remove", sprite.Number);
            Pixels.Remove(sprite.Number);
            Removed.Add(sprite.Number);
            Modified = true;
        }

        /// <summary>
        /// What a test says uses a sprite, as the editor's check of a delete would find it.
        /// </summary>
        public readonly Dictionary<int, string> UsedBy = new Dictionary<int, string>();

        public string Uses(int number)
        {
            string uses;
            return UsedBy.TryGetValue(number, out uses) ? uses : null;
        }

        public SpritePicture Picture(IList<int> numbers, int scale, int page)
        {
            Record("Picture", string.Join(",", numbers), scale, page);
            Func<int, Size> sizeOf = n =>
            {
                Sprite sprite = _game().RootSpriteFolder.FindSpriteByID(n, true);
                return sprite != null && PixelsOf(n) != null ? new Size(sprite.Width, sprite.Height) : Size.Empty;
            };
            return SpriteSheetPicture.Compose(numbers, sizeOf, n =>
            {
                Size size = sizeOf(n);
                if (size.Width < 1 || size.Height < 1)
                {
                    return null;
                }
                var image = new Bitmap(size.Width, size.Height);
                using (Graphics graphics = Graphics.FromImage(image))
                {
                    graphics.Clear(Color.FromArgb(255, n * 37 % 256, n * 91 % 256, n * 53 % 256));
                }
                return image;
            }, scale, page);
        }
    }
}
