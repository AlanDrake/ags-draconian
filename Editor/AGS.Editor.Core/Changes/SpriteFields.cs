using AGS.Types;
using System;

namespace AGS.Editor
{
    /// <summary>
    /// The fields of a model's sprite that the editor's replace writes (SpriteTools.ReplaceSprite: the
    /// import settings, then NativeMethods.ReplaceSpriteWithBitmap: the size, the color depth, the alpha
    /// channel and the room of the palette), as a value that is put back into a sprite and compared.
    /// </summary>
    internal sealed class SpriteFields : IEquatable<SpriteFields>
    {
        private string _sourceFile;
        private int _frame;
        private int _offsetX;
        private int _offsetY;
        private int _importWidth;
        private int _importHeight;
        private bool _importAsTile;
        private SpriteImportColorDepth _importColorDepth;
        private SpriteImportTransparency _transparentColor;
        private int _transparentColorIndex;
        private bool _remapToGamePalette;
        private bool _remapToRoomPalette;
        private int _width;
        private int _height;
        private int _colorDepth;
        private bool _alphaChannel;
        private int? _colorsLockedToRoom;

        public static SpriteFields Of(Sprite sprite)
        {
            return new SpriteFields
            {
                _sourceFile = sprite.SourceFile,
                _frame = sprite.Frame,
                _offsetX = sprite.OffsetX,
                _offsetY = sprite.OffsetY,
                _importWidth = sprite.ImportWidth,
                _importHeight = sprite.ImportHeight,
                _importAsTile = sprite.ImportAsTile,
                _importColorDepth = sprite.ImportColorDepth,
                _transparentColor = sprite.TransparentColor,
                _transparentColorIndex = sprite.TransparentColorIndex,
                _remapToGamePalette = sprite.RemapToGamePalette,
                _remapToRoomPalette = sprite.RemapToRoomPalette,
                _width = sprite.Width,
                _height = sprite.Height,
                _colorDepth = sprite.ColorDepth,
                _alphaChannel = sprite.AlphaChannel,
                _colorsLockedToRoom = sprite.ColorsLockedToRoom,
            };
        }

        public int Width
        {
            get { return _width; }
        }

        public int Height
        {
            get { return _height; }
        }

        public void ApplyTo(Sprite sprite)
        {
            sprite.SourceFile = _sourceFile;
            sprite.Frame = _frame;
            sprite.OffsetX = _offsetX;
            sprite.OffsetY = _offsetY;
            sprite.ImportWidth = _importWidth;
            sprite.ImportHeight = _importHeight;
            sprite.ImportAsTile = _importAsTile;
            sprite.ImportColorDepth = _importColorDepth;
            sprite.TransparentColor = _transparentColor;
            sprite.TransparentColorIndex = _transparentColorIndex;
            sprite.RemapToGamePalette = _remapToGamePalette;
            sprite.RemapToRoomPalette = _remapToRoomPalette;
            sprite.Width = _width;
            sprite.Height = _height;
            sprite.ColorDepth = _colorDepth;
            sprite.AlphaChannel = _alphaChannel;
            sprite.ColorsLockedToRoom = _colorsLockedToRoom;
        }

        public bool Equals(SpriteFields other)
        {
            return other != null && _sourceFile == other._sourceFile && _frame == other._frame && _offsetX == other._offsetX &&
                _offsetY == other._offsetY && _importWidth == other._importWidth && _importHeight == other._importHeight &&
                _importAsTile == other._importAsTile && _importColorDepth == other._importColorDepth &&
                _transparentColor == other._transparentColor && _transparentColorIndex == other._transparentColorIndex &&
                _remapToGamePalette == other._remapToGamePalette && _remapToRoomPalette == other._remapToRoomPalette &&
                _width == other._width && _height == other._height && _colorDepth == other._colorDepth &&
                _alphaChannel == other._alphaChannel && _colorsLockedToRoom == other._colorsLockedToRoom;
        }

        public override bool Equals(object obj)
        {
            return Equals(obj as SpriteFields);
        }

        public override int GetHashCode()
        {
            return _width ^ (_height << 16);
        }
    }
}
