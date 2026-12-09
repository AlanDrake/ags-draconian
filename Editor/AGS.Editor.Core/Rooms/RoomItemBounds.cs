using System;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// The rectangles of a room's objects and characters in room coordinates, as the room pane draws and hits
    /// them. The size of a sprite comes from a function: the model's (SpriteSize, what the project lists) or the
    /// WinForms editor's, from its loaded sprite set.
    /// </summary>
    public static class RoomItemBounds
    {
        // The box of a character that has no frame to draw
        private const int NO_FRAME_SIZE = 10;

        /// <summary>
        /// The rectangle of something of this size at this position, placed by its anchor (a fraction of its size)
        /// and its offset.
        /// </summary>
        public static Rectangle BoundingBox(int x, int y, int width, int height, GraphicAnchor anchor, Point offset)
        {
            return new Rectangle(x - (int)Math.Round(width * anchor.X) + offset.X, y - (int)Math.Round(height * anchor.Y) + offset.Y, width, height);
        }

        /// <summary>
        /// The size the project's sprite list gives a sprite; empty for a number it does not list.
        /// </summary>
        public static Size SpriteSize(Game game, int spriteNumber)
        {
            Sprite sprite = game.RootSpriteFolder.FindSpriteByID(spriteNumber, true);
            return sprite != null ? new Size(sprite.Width, sprite.Height) : Size.Empty;
        }

        public static Rectangle Of(Game game, RoomObject obj)
        {
            return Of(obj, number => SpriteSize(game, number));
        }

        /// <summary>
        /// The rectangle of an object: its sprite at its position.
        /// </summary>
        public static Rectangle Of(RoomObject obj, Func<int, Size> spriteSize)
        {
            Size size = spriteSize(obj.Image);
            return BoundingBox(obj.StartX, obj.StartY, size.Width, size.Height, obj.GraphicAnchor, obj.GraphicOffset);
        }

        public static Rectangle Of(Game game, Character character)
        {
            return Of(character, game.FindViewByID(character.NormalView), number => SpriteSize(game, number));
        }

        /// <summary>
        /// The rectangle of a character at its starting position: the first frame of the first loop of its normal
        /// view (normalView, which may be null); without such a frame, a box of 10 by 10 around the position.
        /// </summary>
        public static Rectangle Of(Character character, View normalView, Func<int, Size> spriteSize)
        {
            if (normalView == null || normalView.Loops.Count == 0 || normalView.Loops[0].Frames.Count == 0)
            {
                return new Rectangle(character.StartX - NO_FRAME_SIZE / 2, character.StartY - NO_FRAME_SIZE / 2,
                    NO_FRAME_SIZE, NO_FRAME_SIZE);
            }
            Size size = spriteSize(normalView.Loops[0].Frames[0].Image);
            return BoundingBox(character.StartX, character.StartY, size.Width, size.Height, character.GraphicAnchor,
                character.GraphicOffset);
        }
    }
}
