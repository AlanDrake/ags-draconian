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
//
// The library as a host of the editors' drawing (editor_drawing.h): the game, its palette, its sprites and its
// fonts, and the functions of the game's settings and fonts.
//
//=============================================================================
#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

#include "agsn_internal.h"
#include "data/assetmanager.h"
#include "editor_drawing.h"
#include "font/fonts.h"
#include "gui/guidefines.h"
#include "gui/guimain.h"
#include "util/file.h"
#include "util/path.h"
#include "util/utf8.h"

using AGS::Common::AssetManager;
using AGS::Common::Bitmap;
using AGS::Common::Error;
using AGS::Common::PixelBuffer;
using AGS::Common::String;
using AGS::Common::kPxFmt_A8R8G8B8;
using AGS::Common::sprkey_t;
using AgsNative::GuardHandle;
using AgsNative::GuardResult;
using AgsNative::Require;
namespace Path = AGS::Common::Path;
namespace File = AGS::Common::File;
namespace GUI = AGS::Common::GUI;

static Bitmap *InitializeSprite(sprkey_t /*index*/, Bitmap *image, uint32_t & /*sprite_flags*/)
{
    return image;
}

// The host's part of editor_drawing.h
GameDef thisgame;
static RGB GamePalette[256] = {};
RGB *palette = GamePalette;
AGS::Common::SpriteCache spriteset(thisgame.SpriteInfos, {nullptr, InitializeSprite, nullptr, nullptr});

namespace AgsNative
{

// The font numbers are 0 to kMaxFonts - 1
static const int kMaxFonts = 1024;

// The font files' folders; null until agsn_game_setup
static std::unique_ptr<AssetManager> FontAssets;
// Which numbers of thisgame.Fonts are fonts that agsn_font_set loaded
static std::vector<bool> FontsSet;

void RequireGame()
{
    if (!FontAssets)
        throw Error(AGSN_E_INVALID_ARG, "The game is not set up: call agsn_game_setup first.");
}

void RequireFont(int font)
{
    RequireGame();
    if (font < 0 || font >= kMaxFonts)
        throw Error(AGSN_E_INVALID_ARG, "Font %d: a font number is 0 to %d.", font, kMaxFonts - 1);
    if (static_cast<size_t>(font) >= FontsSet.size() || !FontsSet[font])
        throw Error(AGSN_E_INVALID_ARG, "Font %d is not set.", font);
    if (!is_font_loaded(font))
        throw Error(AGSN_E_INTERNAL, "Font %d is set and not loaded.", font);
}

void RequireFontAndOutline(int font)
{
    RequireFont(font);
    const int outline = thisgame.Fonts[font].Outline;
    if (outline >= 0)
        RequireFont(outline);
}

// An image of what the bridge puts on its DC: an 8-bit bitmap through the game's palette, a 32-bit one as it is;
// opaque, as the DC has no alpha
static agsn_image *ImageAsShown(const Bitmap &bitmap)
{
    auto image = std::make_unique<agsn_image>();
    image->Pixels = PixelBuffer(bitmap.GetWidth(), bitmap.GetHeight(), kPxFmt_A8R8G8B8);
    image->SourceFormat = kPxFmt_A8R8G8B8;
    for (int y = 0; y < bitmap.GetHeight(); ++y)
    {
        uint32_t *line = reinterpret_cast<uint32_t *>(image->Pixels.GetLine(y));
        for (int x = 0; x < bitmap.GetWidth(); ++x)
        {
            const int pixel = bitmap.GetPixel(x, y);
            line[x] = (bitmap.GetColorDepth() == 8)
                          ? makeacol32(palette[pixel].r, palette[pixel].g, palette[pixel].b, 255)
                          : makeacol32(getr32(pixel), getg32(pixel), getb32(pixel), 255);
        }
    }
    return image.release();
}

} // namespace AgsNative

using AgsNative::FontAssets;
using AgsNative::FontsSet;
using AgsNative::ImageAsShown;
using AgsNative::kMaxFonts;
using AgsNative::RequireFont;
using AgsNative::RequireFontAndOutline;
using AgsNative::RequireGame;

extern "C"
{
    AGSN_API int agsn_game_setup(const char *project_dir, int32_t color_depth, int32_t antialias_fonts,
                                 int32_t clip_gui_controls, const agsn_rgba *palette256)
    {
        return GuardResult(
            [=]
            {
                Require(project_dir != nullptr, "No project folder.");
                Require(color_depth == 8 || color_depth == 16 || color_depth == 32,
                        "The game's color depth is 8, 16 or 32.");
                if (!File::IsDirectory(project_dir))
                    throw Error(AGSN_E_IO, "The project folder '%s' does not exist.", project_dir);
                if (!FontAssets)
                {
                    FontAssets = std::make_unique<AssetManager>();
                    init_font_renderer(FontAssets.get());
                }
                free_all_fonts();
                FontsSet.clear();
                thisgame.Fonts.clear();
                thisgame.FontCount = 0;
                FontAssets->RemoveAllLibraries();
                FontAssets->AddLibrary(project_dir);
                FontAssets->AddLibrary(Path::ConcatPaths(project_dir, "Fonts"));

                thisgame.BytesPerPixel = color_depth / 8;
                thisgame.Options[OPT_ANTIALIASFONTS] = antialias_fonts != 0;
                thisgame.Options[OPT_CLIPGUICONTROLS] = clip_gui_controls != 0;
                thisgame.Options[OPT_GAMETEXTENCODING] = 65001; // UTF-8, always
                GUI::Options.ClipControls = clip_gui_controls != 0;
                for (int i = 0; i < 256; ++i)
                {
                    palette[i] =
                        palette256 ? RGB{palette256[i].r, palette256[i].g, palette256[i].b, 0} : RGB{0, 0, 0, 0};
                }
                set_palette(palette);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_font_set(int32_t number, const char *file_name, const agsn_font_info *info, int32_t force_reload)
    {
        return GuardResult(
            [=]
            {
                RequireGame();
                Require(number >= 0 && number < kMaxFonts, "A font number is 0 to 1023.");
                Require(file_name != nullptr && file_name[0] != 0, "No font file.");
                Require(info != nullptr, "No font settings.");
                Require(info->height_defined_by >= AGSN_FONT_HEIGHT_NOMINAL &&
                            info->height_defined_by <= AGSN_FONT_HEIGHT_CUSTOM,
                        "Unknown height definition.");
                Require(info->outline_style >= AGSN_FONT_OUTLINE_NONE && info->outline_style <= AGSN_FONT_OUTLINE_FONT,
                        "Unknown outline style.");
                Require(info->outline_style != AGSN_FONT_OUTLINE_FONT ||
                            (info->outline_font >= 0 && info->outline_font < kMaxFonts && info->outline_font != number),
                        "An outline font is another font's number.");
                Require(info->auto_outline_style == FontDef::kSquared || info->auto_outline_style == FontDef::kRounded,
                        "Unknown automatic outline style.");
                Require(info->point_size >= 0 && info->size_multiplier >= 0, "A font's size is not negative.");

                if (number >= thisgame.FontCount)
                {
                    thisgame.FontCount = number + 1;
                    thisgame.Fonts.resize(thisgame.FontCount);
                    FontsSet.resize(thisgame.FontCount);
                }
                // As the bridge's GameFontUpdated makes it from AGS.Types.Font
                FontDef font_info = thisgame.Fonts[number];
                font_info.SourceFileName = file_name;
                font_info.Size = info->point_size;
                font_info.SizeMultiplier = info->size_multiplier;
                font_info.OffsetY = info->vertical_offset;
                font_info.LineSpacing = info->line_spacing;
                font_info.CharacterSpacing = info->character_spacing;
                uint32_t flags = 0;
                if (info->point_size == 0)
                    flags |= FFLG_SIZEMULTIPLIER;
                if (info->height_defined_by == AGSN_FONT_HEIGHT_NOMINAL)
                    flags |= FFLG_LOGICALNOMINALHEIGHT;
                else if (info->height_defined_by == AGSN_FONT_HEIGHT_CUSTOM)
                    flags |= FFLG_LOGICALCUSTOMHEIGHT;
                font_info.Flags = flags;
                switch (info->outline_style)
                {
                case AGSN_FONT_OUTLINE_AUTOMATIC: font_info.Outline = FONT_OUTLINE_AUTO; break;
                case AGSN_FONT_OUTLINE_FONT: font_info.Outline = info->outline_font; break;
                default: font_info.Outline = FONT_OUTLINE_NONE; break;
                }
                font_info.AutoOutlineStyle = static_cast<enum FontDef::AutoOutlineStyle>(info->auto_outline_style);
                font_info.AutoOutlineThickness = info->auto_outline_thickness;

                // A number that is not set may hold the definition of a failed load or of an unloaded font: the
                // comparison in UpdateFont would see no change
                const bool was_set = FontsSet[number];
                FontsSet[number] = false;
                if (!FontAssets->DoesAssetExist(file_name))
                    throw Error(AGSN_E_IO, "The font file '%s' is in neither the project folder nor its Fonts folder.",
                                file_name);
                if (!UpdateFont(number, font_info, force_reload != 0 || !was_set))
                {
                    freefont(number);
                    throw Error(AGSN_E_FORMAT, "No font renderer takes the font file '%s'.", file_name);
                }
                FontsSet[number] = true;
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_font_unload(int32_t number)
    {
        return GuardResult(
            [=]
            {
                RequireGame();
                Require(number >= 0 && number < kMaxFonts, "A font number is 0 to 1023.");
                if (static_cast<size_t>(number) >= FontsSet.size() || !FontsSet[number])
                    throw Error(AGSN_E_INVALID_ARG, "Font %d is not set.", number);
                freefont(number);
                FontsSet[number] = false;
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_font_get_metrics(int32_t number, agsn_font_metrics *metrics)
    {
        return GuardResult(
            [=]
            {
                Require(metrics != nullptr, "No metrics.");
                RequireFont(number);
                *metrics = {};
                metrics->real_height = get_font_real_height(number);
                metrics->line_spacing = get_font_linespacing(number);
                metrics->topmost_char = get_font_topmost_char_code(number);
                const Rect bbox = get_font_glyph_bbox(number);
                metrics->bbox_x = bbox.Left;
                metrics->bbox_y = bbox.Top;
                metrics->bbox_width = bbox.GetWidth();
                metrics->bbox_height = bbox.GetHeight();
                metrics->is_bitmap_font = is_bitmap_font(number) ? 1 : 0;
                // The name, cut before a character that does not fit with the zero
                const char *name = get_font_name(number);
                size_t length = 0;
                for (const char *at = name; at && *at;)
                {
                    Utf8::Rune rune = 0;
                    const size_t char_size = Utf8::GetChar(at, Utf8::UtfSz, &rune);
                    if (char_size == 0 || length + char_size >= sizeof(metrics->name))
                        break;
                    length += char_size;
                    at += char_size;
                }
                if (name)
                    std::memcpy(metrics->name, name, length);
                metrics->name[length] = 0;
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_font_get_char_codes(int32_t number, int32_t *codes, int32_t capacity, int32_t *count)
    {
        return GuardResult(
            [=]
            {
                Require(count != nullptr, "No count.");
                Require(capacity >= 0, "A capacity is not negative.");
                RequireFont(number);
                const std::vector<int> *valid = get_font_valid_char_codes(number);
                *count = valid ? static_cast<int32_t>(valid->size()) : 0;
                if (!codes)
                    return AGSN_OK;
                if (capacity < *count)
                    throw Error(AGSN_E_BUFFER_TOO_SMALL, "The font has %d character codes, the buffer takes %d.",
                                *count, capacity);
                if (valid)
                    std::copy(valid->begin(), valid->end(), codes);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_font_find_ttf_size(const char *file_name, int32_t pixel_height, int32_t *point_size)
    {
        return GuardResult(
            [=]
            {
                RequireGame();
                Require(file_name != nullptr, "No font file.");
                Require(point_size != nullptr, "No point size.");
                Require(pixel_height > 0 && pixel_height < 0x10000, "A pixel height is 1 to 65535.");
                if (!FontAssets->DoesAssetExist(file_name))
                    throw Error(AGSN_E_IO, "The font file '%s' is in neither the project folder nor its Fonts folder.",
                                file_name);
                int height = 0;
                if (!MeasureFontHeight(file_name, pixel_height, height))
                    throw Error(AGSN_E_FORMAT, "The font file '%s' is no TTF font.", file_name);
                *point_size = height;
                return AGSN_OK;
            });
    }

    AGSN_API agsn_image *agsn_font_draw_table(int32_t number, const agsn_font_table *table)
    {
        return GuardHandle(
            [=]() -> agsn_image *
            {
                Require(table != nullptr, "No table.");
                RequireFont(number);
                Require(table->cell_width > 0 && table->cell_height > 0 && table->columns > 0 && table->rows > 0,
                        "The cells and their number are above zero.");
                Require(table->cell_space_x >= 0 && table->cell_space_y >= 0 && table->first_cell >= 0,
                        "The spaces and the first cell are not negative.");
                const int64_t width =
                    int64_t{table->columns} * (int64_t{table->cell_width} + table->cell_space_x) + table->cell_space_x;
                const int64_t height =
                    int64_t{table->rows} * (int64_t{table->cell_height} + table->cell_space_y) + table->cell_space_y;
                Require(width <= 0x4000 && height <= 0x4000, "A table is at most 16384 pixels a side.");
                FontTableLayout layout;
                layout.DrawX = table->draw_x;
                layout.DrawY = table->draw_y;
                layout.CellWidth = table->cell_width;
                layout.CellHeight = table->cell_height;
                layout.CellSpaceX = table->cell_space_x;
                layout.CellSpaceY = table->cell_space_y;
                layout.Columns = table->columns;
                layout.Rows = table->rows;
                layout.FirstCell = table->first_cell;
                std::unique_ptr<Bitmap> bitmap = DrawFontTable(number, table->only_valid_chars != 0, layout);
                if (!bitmap)
                    throw Error(AGSN_E_FORMAT, "Font %d has no character table.", number);
                return ImageAsShown(*bitmap);
            });
    }

    AGSN_API agsn_image *agsn_font_draw_text(int32_t number, const char *text, const agsn_font_text *layout)
    {
        return GuardHandle(
            [=]() -> agsn_image *
            {
                Require(text != nullptr, "No text.");
                Require(layout != nullptr, "No layout.");
                Require(layout->width > 0 && layout->height > 0 && layout->width <= 0x4000 && layout->height <= 0x4000,
                        "An image is 1 to 16384 pixels a side.");
                if (layout->outline)
                    RequireFontAndOutline(number);
                else
                    RequireFont(number);
                // The bridge's line splitting does not take '\r'
                String lines = text;
                lines.Replace("\r\n", "\n");
                FontTextLayout text_layout;
                text_layout.Width = layout->width;
                text_layout.Height = layout->height;
                text_layout.TextX = layout->text_x;
                text_layout.TextY = layout->text_y;
                text_layout.MaxWidth = layout->max_width;
                text_layout.FrameHeight = layout->height - layout->text_y;
                text_layout.RightToLeft = layout->right_to_left != 0;
                text_layout.UseOutline = layout->outline != 0;
                std::unique_ptr<Bitmap> bitmap = DrawFontText(lines, number, text_layout);
                if (!bitmap)
                    throw Error(AGSN_E_FORMAT, "Font %d cannot draw the text.", number);
                return ImageAsShown(*bitmap);
            });
    }

} // extern "C"
