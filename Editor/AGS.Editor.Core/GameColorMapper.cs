using AGS.Types;

namespace AGS.Editor
{
    /// <summary>
    /// A game's color numbers: in an 8-bit game an index of its palette, else a 32-bit ARGB.
    /// </summary>
    public sealed class GameColorMapper : IColorMapper
    {
        private readonly Game _game;

        public GameColorMapper(Game game)
        {
            _game = game;
        }

        public int MapRgbColorToAgsColorNumber(System.Drawing.Color rgbColor)
        {
            if (_game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return GameColors.FindNearestColorInGamePalette(rgbColor, _game.Palette);
            }
            return GameColors.ColorToAgsColorNumberDirect(rgbColor);
        }

        // An 8-bit number outside the palette is black, fully transparent
        public System.Drawing.Color MapAgsColorNumberToRgbColor(int agsColorNumber)
        {
            if (_game.Settings.ColorDepth == GameColorDepth.Palette)
            {
                return agsColorNumber < 0 || agsColorNumber >= _game.Palette.Length ?
                    System.Drawing.Color.FromArgb(0) : _game.Palette[agsColorNumber].Color;
            }
            return GameColors.AgsColorNumberToColorDirect(agsColorNumber);
        }
    }
}
