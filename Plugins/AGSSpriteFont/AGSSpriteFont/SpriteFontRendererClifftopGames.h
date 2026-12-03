#pragma once
#include "SpriteFontRenderer.h"
class SpriteFontRendererClifftopGames : public SpriteFontRenderer
{
public:
    SpriteFontRendererClifftopGames(IAGSEngine *engine);
    ~SpriteFontRendererClifftopGames() override;

    bool SupportsExtendedCharacters(int fontNumber) override;
    void RenderText(const char *text, int fontNumber, BITMAP *destination, int x, int y, int color) override;

private:
    void Draw(BITMAP *src, BITMAP *dest, int dest_x, int dest_y, int src_x, int src_y, int width, int height,
              int color);
};
