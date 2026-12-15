using System;
using System.Drawing;
using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// How an image is converted into a sprite (agsn_sprite_import): the sprite's import settings as the editor gives
    /// them to the conversion, after it has fitted them to the image.
    /// </summary>
    public struct NativeSpriteImportOptions
    {
        // GameDefault: the game's color depth; Indexed8Bit: an 8-bit sprite in a 16- or 32-bit game
        public SpriteImportColorDepth ColorDepth;
        public SpriteImportTransparency Transparency;
        // 0 to 255, for SpriteImportTransparency.PaletteIndex
        public int TransparentColorIndex;
        // an indexed image's colors to the nearest of the game's palette (an 8-bit game)
        public bool RemapToGamePalette;
        // the same, with the background slots of the room's palette too
        public bool RemapToRoomPalette;
        // keep the image's alpha channel, if it has one (a 32-bit game)
        public bool ImportAlpha;
    }

    /// <summary>
    /// The conversion of an imported image into a sprite of the game, as the tools import a sprite
    /// (DataUtil::ConvertSpriteForGame through ags_editor_native). A failed call throws an AGSEditorException with the
    /// library's text.
    /// </summary>
    public static class NativeSpriteImport
    {
        /// <summary>
        /// A new image in the game's format, or Indexed8 for an 8-bit sprite of a deeper game. gamePalette is the
        /// game's 256 entries, their colors and uses, or null for black; roomPalette, which may be null, the 256 colors
        /// of the room whose background slots a sprite remapped to the room's palette takes. An 8-bit result carries
        /// the palette that the game draws it with. The caller disposes the result.
        /// </summary>
        public static NativeImage Convert(NativeImage source, NativeSpriteImportOptions options, GameColorDepth gameDepth,
            PaletteEntry[] gamePalette, Color[] roomPalette)
        {
            if (gamePalette != null && gamePalette.Length != 256)
            {
                throw new ArgumentException("A game's palette has 256 entries.");
            }
            if (roomPalette != null && roomPalette.Length != 256)
            {
                throw new ArgumentException("A room's palette has 256 colors.");
            }
            var import = new AgsnSpriteImport
            {
                GameColorDepth = (int)gameDepth * 8,
                TargetColorDepth = (int)options.ColorDepth,
                Transparency = (int)options.Transparency,
                TransparentIndex = options.TransparentColorIndex,
                RemapToGamePalette = options.RemapToGamePalette ? 1 : 0,
                RemapToRoomPalette = options.RemapToRoomPalette ? 1 : 0,
                ImportAlpha = options.ImportAlpha ? 1 : 0,
            };
            AgsnRgba[] colors = null;
            byte[] uses = null;
            if (gamePalette != null)
            {
                colors = new AgsnRgba[256];
                uses = new byte[256];
                for (int i = 0; i < 256; ++i)
                {
                    Color color = gamePalette[i].Color;
                    colors[i] = new AgsnRgba { R = color.R, G = color.G, B = color.B, A = 255 };
                    uses[i] = (byte)gamePalette[i].ColorType;
                }
            }
            AgsnRgba[] room = roomPalette != null ? NativeImage.ToRgba(roomPalette) : null;
            return new NativeImage(NativeApi.Check(NativeApi.agsn_sprite_convert(source.Handle, ref import, colors,
                uses, room)));
        }
    }
}
