#pragma once
#include <map>

#include "CharacterEntry.h"
#include "plugin/agsplugin.h"
class VariableWidthFont
{
public:
    VariableWidthFont();
    ~VariableWidthFont();
    void SetGlyph(int character, int x, int y, int width, int height);
    void SetLineHeightAdjust(int line_height, int spacing_height, int spacing_override);
    int SpriteNumber;
    int FontReplaced;
    int Spacing;
    std::map<char, CharacterEntry> characters;
    // Clifftop Games custom plugin support
    int LineHeightAdjust;
    int LineSpacingAdjust;
    int LineSpacingOverride;
};
