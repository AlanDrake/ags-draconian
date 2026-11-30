#pragma once
#include "VariableWidthSpriteFont.h"

class VariableWidthSpriteFontRendererClifftopGames : public VariableWidthSpriteFontRenderer
{
public:
    VariableWidthSpriteFontRendererClifftopGames(IAGSEngine *engine);
    ~VariableWidthSpriteFontRendererClifftopGames() override;

    void RenderText(const char *text, int fontNumber, BITMAP *destination, int x, int y, int color) override;

private:
    void Draw(BITMAP *src, BITMAP *dest, int destx, int desty, int srcx, int srcy, int width, int height, int color);
};
