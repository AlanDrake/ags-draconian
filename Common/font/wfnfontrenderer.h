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

#include <array>
#include <map>
#include <memory>

#include "data/assetmanager.h"
#include "font/agsfontrenderer.h"
#include "font/wfnfont.h"
#include "platform/types.h"

class WFNFontRenderer : public IAGSFontRendererInternal
{
public:
    // IAGSFontRenderer implementation
    bool LoadFromDisk(int font_number, int font_size) override;
    void FreeMemory(int font_number) override;
    bool SupportsExtendedCharacters(int font_number) override;
    int GetTextWidth(const char *text, int font_number) override;
    int GetTextHeight(const char *text, int font_number) override;
    void RenderText(const char *text, int font_number, BITMAP *destination, int x, int y, int color) override;
    void AdjustYCoordinateForFont(int *ycoord, int font_number) override;
    void EnsureTextValidForFont(char *text, int font_number) override;

    // IAGSFontRenderer2 implementation
    int GetVersion() override { return 26; /* first compatible engine API version */ }
    const char *GetRendererName() override { return "WFNFontRenderer"; }
    const char *GetFontName(int /*font_number*/) override { return ""; }
    int GetFontHeight(int font_number) override;
    int GetLineSpacing(int font_number) override { return 0; /* no specific spacing */ }

    // IAGSFontRendererInternal implementation
    bool IsBitmapFont() override;
    bool LoadFromDiskEx(int font_number, int font_size, const String &filename, const FontRenderParams *params,
                        FontMetrics *metrics) override;
    void GetFontMetrics(int font_number, FontMetrics *metrics) override;
    void AdjustFontForAntiAlias(int /*font_number*/, bool /*aa_mode*/) override { /* do nothing */ }
    void GetCharCodeRange(int font_number, std::pair<int, int> *char_codes) override;
    void GetValidCharCodes(int font_number, std::vector<int> &char_codes) override;
    void SetCharacterSpacing(int font_number, int spacing) override;
    void SetBlendMode(AGS::Common::BlendMode blend_mode) override;
    // Enable or disable solid-color stencil rendering.
    void SetStencilMode(bool enabled) override { _stencilMode = enabled; }

    int GetFontBitsPerPixel(int font_number) const;
    // Set eligible palette entries for 8-bit WFN grayscale shading.
    void SetPaletteEligibility(const std::array<bool, 256> &palette_eligible);

    WFNFontRenderer(AGS::Common::AssetManager *mgr) : _amgr(mgr) {}
    virtual ~WFNFontRenderer() = default;

private:
    void RenderTextInternal(const char *text, int font_number, BITMAP *destination, int x, int y, int color,
                            bool silhouette);

    void BuildPaletteShadeColors(int color, int base_shade, color_t shade_colors[16]) const;

    struct FontData
    {
        std::unique_ptr<WFNFont> Font;
        FontRenderParams Params;
        int CharacterSpacing;
    };
    std::map<int, FontData> _fontData;
    AGS::Common::AssetManager *_amgr = nullptr;
    AGS::Common::BlendMode _blendMode = AGS::Common::kBlend_Normal;
    std::array<bool, 256> _paletteEligible = {};
    bool _hasPaletteEligibility = false;
    bool _stencilMode = false;
};
