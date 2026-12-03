#include "VariableWidthSpriteFont.h"

#include <cstdint>
#include <cstring>
#include <string>

#include "color.h"


VariableWidthSpriteFontRenderer::VariableWidthSpriteFontRenderer(IAGSEngine *engine)
{
    _engine = engine;
}


VariableWidthSpriteFontRenderer::~VariableWidthSpriteFontRenderer(void) = default;


void VariableWidthSpriteFontRenderer::FreeMemory(int font_id)
{
    for (auto it = _fonts.begin(); it != _fonts.end(); ++it)
    {
        VariableWidthFont *font = *it;
        if (font->FontReplaced == font_id)
        {
            _fonts.erase(it);
            delete font;
            return;
        }
    }
}

bool VariableWidthSpriteFontRenderer::SupportsExtendedCharacters(int fontNumber)
{
    return false;
}

int VariableWidthSpriteFontRenderer::GetTextWidth(const char *text, int fontNumber)
{
    int total = 0;
    VariableWidthFont *font = getFontFor(fontNumber);
    size_t len_text = strlen(text);
    for (size_t i = 0; i < len_text; i++)
    {
        if (font->characters.count(text[i]) > 0)
        {
            total += font->characters[text[i]].Width;
            if (text[i] != ' ')
                total += font->Spacing;
        }
    }
    return total;
}

int VariableWidthSpriteFontRenderer::GetTextHeight(const char *text, int fontNumber)
{
    VariableWidthFont *font = getFontFor(fontNumber);
    size_t len_text = strlen(text);
    for (size_t i = 0; i < len_text; i++)
    {
        if (font->characters.count(text[i]) > 0)
        {
            return font->characters[text[i]].Height;
        }
    }
    return 0;
}

int VariableWidthSpriteFontRenderer::GetFontHeight(int fontNumber)
{
    VariableWidthFont *font = getFontFor(fontNumber);
    if (font->characters.size() > 0)
    {
        return font->characters.begin()->second.Height + font->LineSpacingAdjust;
    }
    return 0;
}

int VariableWidthSpriteFontRenderer::GetLineSpacing(int fontNumber)
{
    // CHECKME: it's not clear whether LineSpacingOverride was ever meant as an
    // actual, normal line spacing. In Clifftop's custom engine this value has
    // been used specifically to tell the spacing for *empty lines* when
    // printing a wrapped text on a GUI Label. Official engine does not have
    // such functionality.
    return 0; // use default (font height)
}

void VariableWidthSpriteFontRenderer::SetSpacing(int font_id, int spacing)
{
    VariableWidthFont *font = getFontFor(font_id);
    font->Spacing = spacing;
}

void VariableWidthSpriteFontRenderer::SetLineHeightAdjust(int font_id, int line_height, int spacing_height,
                                                          int spacing_override)
{
    VariableWidthFont *font = getFontFor(font_id);
    font->LineHeightAdjust = line_height;
    font->LineSpacingAdjust = spacing_height;
    font->LineSpacingOverride = spacing_override;

    char buf[1024];
    snprintf(buf, sizeof(buf),
             "VariableWidth::SetLineHeightAdjust: font %d, lineHeight %d, spacingHeight %d, spacingOverride %d",
             font_id, line_height, spacing_height, spacing_override);
    _engine->PrintDebugConsole(buf);

    if (_engine->version >= 26)
        _engine->NotifyFontUpdated(font_id);
}

void VariableWidthSpriteFontRenderer::EnsureTextValidForFont(char *text, int fontNumber)
{
    VariableWidthFont *font = getFontFor(fontNumber);
    std::string s(text);

    for (int i = (int)s.length() - 1; i >= 0; i--)
    {
        if (font->characters.count(s[i]) == 0)
        {
            s.erase(i, 1);
        }
    }
    text = strcpy(text, s.c_str());
}

void VariableWidthSpriteFontRenderer::SetGlyph(int font_id, int char_code, int x, int y, int width, int height)
{
    VariableWidthFont *font = getFontFor(font_id);
    font->SetGlyph(char_code, x, y, width, height);

    // Only notify engine at the first engine glyph,
    // that should be enough for calculating font height metrics,
    // and will reduce work load (sadly there's no Begin/EndUpdate functions).
    if ((_engine->version >= 26) && (font->characters.size() == 1))
        _engine->NotifyFontUpdated(font_id);
}

void VariableWidthSpriteFontRenderer::SetSprite(int font_id, int sprite_id)
{
    VariableWidthFont *font = getFontFor(font_id);
    font->SpriteNumber = sprite_id;
}

VariableWidthFont *VariableWidthSpriteFontRenderer::getFontFor(int font_id)
{
    VariableWidthFont *font;
    for (size_t i = 0; i < _fonts.size(); i++)
    {
        font = _fonts.at(i);
        if (font->FontReplaced == font_id)
            return font;
    }
    //not found
    font = new VariableWidthFont;
    font->FontReplaced = font_id;
    _fonts.push_back(font);
    return font;
}

void VariableWidthSpriteFontRenderer::RenderText(const char *text, int fontNumber, BITMAP *destination, int x, int y,
                                                 int /*color*/)
{
    VariableWidthFont *font = getFontFor(fontNumber);
    int total_width = 0;
    size_t len_text = strlen(text);
    for (size_t i = 0; i < len_text; i++)
    {
        char c = text[i];

        BITMAP *src = _engine->GetSpriteGraphic(font->SpriteNumber);
        Draw(src, destination, x + total_width, y, font->characters[c].X, font->characters[c].Y,
             font->characters[c].Width, font->characters[c].Height);
        total_width += font->characters[c].Width;
        if (text[i] != ' ')
            total_width += font->Spacing;
    }
}


void VariableWidthSpriteFontRenderer::Draw(BITMAP *src, BITMAP *dest, int dest_x, int dest_y, int src_x, int src_y,
                                           int width, int height)
{
    int32 src_width, src_height, dest_width, dest_height, src_color_depth, dest_color_depth;

    unsigned char **src_char_buffer = _engine->GetRawBitmapSurface(src); //8bit
    uint16_t **src_short_buffer = (uint16_t **)src_char_buffer;          //16bit;
    uint32_t **src_long_buffer = (uint32_t **)src_char_buffer;           //32bit

    unsigned char **dest_char_buffer = _engine->GetRawBitmapSurface(dest); //8bit
    uint16_t **dest_short_buffer = (uint16_t **)dest_char_buffer;          //16bit;
    uint32_t **dest_long_buffer = (uint32_t **)dest_char_buffer;           //32bit

    int transparent_color = _engine->GetBitmapTransparentColor(src);

    _engine->GetBitmapDimensions(src, &src_width, &src_height, &src_color_depth);
    _engine->GetBitmapDimensions(dest, &dest_width, &dest_height, &dest_color_depth);

    if (src_y + height > src_height || src_x + width > src_width || src_x < 0 || src_y < 0)
        return;

    if (width + dest_x > dest_width)
        width = dest_width - dest_x;
    if (height + dest_y > dest_height)
        height = dest_height - dest_y;

    int start_x = MAX(0, (-1 * dest_x));
    int start_y = MAX(0, (-1 * dest_y));

    int src_a, src_r, src_g, src_b, dest_a, dest_r, dest_g, dest_b, final_r, final_g, final_b, final_a, pixel_color;

    for (int x = start_x; x < width; x++)
    {
        for (int y = start_y; y < height; y++)
        {
            int src_row = y + src_y;
            int src_col = x + src_x;
            int dest_row = y + dest_y;
            int dest_col = x + dest_x;
            if (dest_color_depth == 8)
            {
                if (src_char_buffer[src_row][src_col] != transparent_color)
                    dest_char_buffer[dest_row][dest_col] = src_char_buffer[src_row][src_col];
            }
            else if (dest_color_depth == 16)
            {
                if (src_short_buffer[src_row][src_col] != transparent_color)
                    dest_short_buffer[dest_row][dest_col] = src_short_buffer[src_row][src_col];
            }
            else if (dest_color_depth == 32)
            {
                //if (srclongbuffer[srcyy][srcxx] != transColor) destlongbuffer[destyy][destxx] = srclongbuffer[srcyy][srcxx];

                src_a = (geta32(src_long_buffer[src_row][src_col]));

                if (src_a != 0)
                {
                    src_r = getr32(src_long_buffer[src_row][src_col]);
                    src_g = getg32(src_long_buffer[src_row][src_col]);
                    src_b = getb32(src_long_buffer[src_row][src_col]);

                    dest_r = getr32(dest_long_buffer[dest_row][dest_col]);
                    dest_g = getg32(dest_long_buffer[dest_row][dest_col]);
                    dest_b = getb32(dest_long_buffer[dest_row][dest_col]);
                    dest_a = geta32(dest_long_buffer[dest_row][dest_col]);

                    final_r = src_r;
                    final_g = src_g;
                    final_b = src_b;

                    final_a = 255 - (255 - src_a) * (255 - dest_a) / 255;
                    final_r = src_a * final_r / final_a + dest_a * dest_r * (255 - src_a) / final_a / 255;
                    final_g = src_a * final_g / final_a + dest_a * dest_g * (255 - src_a) / final_a / 255;
                    final_b = src_a * final_b / final_a + dest_a * dest_b * (255 - src_a) / final_a / 255;
                    pixel_color = makeacol32(final_r, final_g, final_b, final_a);
                    dest_long_buffer[dest_row][dest_col] = pixel_color;
                }
            }
        }
    }

    _engine->ReleaseBitmapSurface(src);
    _engine->ReleaseBitmapSurface(dest);
}
