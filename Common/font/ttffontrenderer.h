//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
#pragma once

#include <map>

#include "data/assetmanager.h"
#include "font/agsfontrenderer.h"
#include "util/string.h"

struct TTF_Font;

class TTFFontRenderer : public IAGSFontRendererInternal
{
public:
    // IAGSFontRenderer implementation
    bool LoadFromDisk(int font_number, int font_size) override;
    void FreeMemory(int font_number) override;
    bool SupportsExtendedCharacters(int /*font_number*/) override { return true; }
    int GetTextWidth(const char *text, int font_number) override;
    int GetTextHeight(const char *text, int font_number) override;
    void RenderText(const char *text, int font_number, BITMAP *destination, int x, int y, int color) override;
    void AdjustYCoordinateForFont(int *ycoord, int font_number) override;
    void EnsureTextValidForFont(char *text, int font_number) override;

    // IAGSFontRenderer2 implementation
    int GetVersion() override { return 26; /* first compatible engine API version */ }
    const char *GetRendererName() override { return "TTFFontRenderer"; }
    const char *GetFontName(int font_number) override;
    int GetFontHeight(int font_number) override;
    int GetLineSpacing(int font_number) override { return 0; /* no specific spacing */ }

    // IAGSFontRendererInternal implementation
    bool IsBitmapFont() override;
    bool LoadFromDiskEx(int font_number, int font_size, const String &src_filename, const FontRenderParams *params,
                        FontMetrics *metrics) override;
    void GetFontMetrics(int font_number, FontMetrics *metrics) override;
    void AdjustFontForAntiAlias(int font_number, bool aa_mode) override;
    void GetCharCodeRange(int font_number, std::pair<int, int> *char_codes) override;
    void GetValidCharCodes(int font_number, std::vector<int> &char_codes) override;
    void SetCharacterSpacing(int font_number, int spacing) override;
    void SetBlendMode(AGS::Common::BlendMode blend_mode) override;
    // TTF rendering already uses the supplied color and preserves glyph coverage.
    void SetStencilMode(bool /*enabled*/) override { /* no additional action needed */ }

    TTFFontRenderer(AGS::Common::AssetManager *amgr);
    virtual ~TTFFontRenderer();

    //
    // Utility functions
    //
    // Try load the TTF font, find the point size which results in pixel height
    // as close to the requested as possible; report its metrics
    bool MeasureFontOfPixelHeight(const AGS::Common::String &filename, int pixel_height, FontMetrics *metrics);

private:
    TTF_Font *LoadTTF(const AGS::Common::String &filename, int font_size);

    struct FontData
    {
        TTF_Font *Font = nullptr;
        int SizePt = 0; // nominal font size, requested by user
        FontRenderParams Params;
    };
    std::map<int, FontData> _fontData;
    AGS::Common::AssetManager *_amgr = nullptr;
    AGS::Common::BlendMode _blendMode = AGS::Common::kBlend_Normal;
};
