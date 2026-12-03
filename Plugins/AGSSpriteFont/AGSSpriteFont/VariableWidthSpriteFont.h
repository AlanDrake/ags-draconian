#pragma once
#include <vector>

#include "VariableWidthFont.h"
#include "plugin/agsplugin.h"

class VariableWidthSpriteFontRenderer : public IAGSFontRenderer2
{
public:
    VariableWidthSpriteFontRenderer(IAGSEngine *engine);
    virtual ~VariableWidthSpriteFontRenderer();

    void SetGlyph(int font_id, int char_code, int x, int y, int width, int height);
    void SetSprite(int font_id, int sprite_id);
    void SetSpacing(int font_id, int spacing);
    // Clifftop Games custom plugin support
    void SetLineHeightAdjust(int font_id, int line_height, int spacing_height, int spacing_override);

    // IAGSFontRenderer implementation
    bool LoadFromDisk(int fontNumber, int fontSize) override { return true; }
    void FreeMemory(int fontNumber) override;
    bool SupportsExtendedCharacters(int fontNumber) override;
    int GetTextWidth(const char *text, int fontNumber) override;
    int GetTextHeight(const char *text, int fontNumber) override;
    void RenderText(const char *text, int fontNumber, BITMAP *destination, int x, int y, int color) override;
    void AdjustYCoordinateForFont(int *ycoord, int fontNumber) override {}
    void EnsureTextValidForFont(char *text, int fontNumber) override;
    // IAGSFontRenderer2 implementation
    int GetVersion() override { return 26; /* compatible engine API ver */ }
    const char *GetRendererName() override { return "VariableWidthSpriteFontRenderer"; }
    const char *GetFontName(int fontNumber) override { return ""; /* not supported */ }
    int GetFontHeight(int fontNumber) override;
    int GetLineSpacing(int fontNumber) override;

protected:
    IAGSEngine *_engine;
    std::vector<VariableWidthFont *> _fonts;
    VariableWidthFont *getFontFor(int font_id);
    void Draw(BITMAP *src, BITMAP *dest, int dest_x, int dest_y, int src_x, int src_y, int width, int height);
};
