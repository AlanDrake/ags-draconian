#include "VariableWidthFont.h"


VariableWidthFont::VariableWidthFont()
{
    Spacing = 0;
    FontReplaced = 0;
    SpriteNumber = 0;
    LineHeightAdjust = 0;
    LineSpacingAdjust = 0;
    LineSpacingOverride = 0;
}


VariableWidthFont::~VariableWidthFont(void) = default;

void VariableWidthFont::SetGlyph(int character, int x, int y, int width, int height)
{
    characters[character].X = x;
    characters[character].Y = y;
    characters[character].Width = width;
    characters[character].Height = height;
    characters[character].Character = character;
}

void VariableWidthFont::SetLineHeightAdjust(int line_height, int spacing_height, int spacing_override)
{
    LineHeightAdjust = line_height;
    LineSpacingAdjust = spacing_height;
    LineSpacingOverride = spacing_override;
}
