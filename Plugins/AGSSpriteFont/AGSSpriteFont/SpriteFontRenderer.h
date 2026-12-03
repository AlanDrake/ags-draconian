#pragma once
#include <vector>

#include "SpriteFont.h"
#include "plugin/agsplugin.h"
class SpriteFontRenderer : public IAGSFontRenderer2
{
public:
    SpriteFontRenderer(IAGSEngine *engine);
    virtual ~SpriteFontRenderer();

    void SetSpriteFont(int font_id, int sprite, int rows, int columns, int char_width, int char_height, int char_min,
                       int char_max, bool use_32bit);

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
    const char *GetRendererName() override { return "SpriteFontRenderer"; }
    const char *GetFontName(int fontNumber) override { return ""; /* not supported */ }
    int GetFontHeight(int fontNumber) override;
    int GetLineSpacing(int fontNumber) override { return 0; /* not specified */ }

protected:
    SpriteFont *getFontFor(int font_id);
    void Draw(BITMAP *src, BITMAP *dest, int dest_x, int dest_y, int src_x, int src_y, int width, int height);
    std::vector<SpriteFont *> _fonts;
    IAGSEngine *_engine;
};
