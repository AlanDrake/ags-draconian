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
#include "editor_drawing.h"

#include <algorithm>

#include "font/agsfontrenderer.h"
#include "font/fonts.h"
#include "game/game_version.h"
#include "gfx/blender.h"
#include "gfx/gfx_def.h"
#include "gui/guidefines.h"
#include "util/utf8.h"

using namespace AGS::Common;

// Safely gets a sprite, if the sprite does not exist then returns a placeholder (sprite 0)
Bitmap *GetSprite(int spnr)
{
    if (!spriteset.DoesSpriteExist(spnr))
        return spriteset[0]; // return a placeholder
    return spriteset[spnr];
}

bool ReloadFont(int font)
{
    return load_font_size(font, thisgame.Fonts[font]);
}

bool MeasureFontHeight(const String &filename, int pixel_height, int &formal_height)
{
    FontMetrics metrics;
    if (!load_font_metrics(filename, pixel_height, metrics))
        return false;
    formal_height = metrics.NominalHeight;
    return true;
}

bool UpdateFont(int font, const FontDef &font_def, bool force_reload)
{
    FontDef &font_info = thisgame.Fonts[font];
    force_reload |= font_def.SourceFileName != font_info.SourceFileName || font_def.Size != font_info.Size ||
                    font_def.SizeMultiplier != font_info.SizeMultiplier || font_def.Flags != font_info.Flags;
    font_info = font_def;
    if (force_reload)
        return ReloadFont(font);
    set_fontinfo(font, font_info);
    return true;
}

static void PutBlockStretched(Bitmap *g, int xpt, int ypt, Bitmap *tblock, int nsx, int nsy)
{
    if (tblock->GetBPP() != thisgame.BytesPerPixel)
    {
        Bitmap *tempst = BitmapHelper::CreateBitmapCopy(tblock, thisgame.BytesPerPixel * 8);
        int ww, vv;
        for (ww = 0; ww < tblock->GetWidth(); ww++)
        {
            for (vv = 0; vv < tblock->GetHeight(); vv++)
            {
                if (tblock->GetPixel(ww, vv) == tblock->GetMaskColor())
                    tempst->PutPixel(ww, vv, tempst->GetMaskColor());
            }
        }
        g->StretchBlt(tempst, RectWH(xpt, ypt, nsx, nsy), kBitmap_Transparency);
        delete tempst;
    }
    else
        g->StretchBlt(tblock, RectWH(xpt, ypt, nsx, nsy), kBitmap_Transparency);
}

// draw_gui_sprite is supported formally, without actual blending and other effects
// This is one ugly function... a "simplified" alternative of the engine's one;
// but with extra hacks, due to how sprites are stored while working in editor.
static void DrawGUISprite(Bitmap *g, Bitmap *blptr, int atxp, int atyp)
{
    Bitmap *towrite = blptr;
    int needtofree = 0, main_color_depth = thisgame.BytesPerPixel * 8;

    if ((blptr->GetBPP() > 1) && (main_color_depth == 8))
    {
        towrite = BitmapHelper::CreateBitmap(blptr->GetWidth(), blptr->GetHeight(), 8);
        needtofree = 1;
        towrite->Clear(towrite->GetMaskColor());
        int xxp, yyp, tmv;
        for (xxp = 0; xxp < blptr->GetWidth(); xxp++)
        {
            for (yyp = 0; yyp < blptr->GetHeight(); yyp++)
            {
                tmv = blptr->GetPixel(xxp, yyp);
                if (tmv != blptr->GetMaskColor())
                    towrite->PutPixel(xxp, yyp, makecol8(getr16(tmv), getg16(tmv), getb16(tmv)));
            }
        }
    }

    int nwid = towrite->GetWidth(), nhit = towrite->GetHeight();
    PutBlockStretched(g, atxp, atyp, towrite, nwid, nhit);
    if (needtofree)
        delete towrite;
}

void draw_gui_sprite(Bitmap *g, int sprnum, int atxp, int atyp, BlendMode /*blend_mode*/)
{
    DrawGUISprite(g, GetSprite(sprnum), atxp, atyp);
}

void draw_gui_sprite(Bitmap *g, int atxp, int atyp, Bitmap *blptr, BlendMode /*blend_mode*/, int /*alpha*/)
{
    DrawGUISprite(g, blptr, atxp, atyp);
}

void draw_gui_sprite_flipped(Bitmap *ds, int pic, int x, int y, BlendMode /*blend_mode*/, GraphicFlip /*flip*/)
{
    DrawGUISprite(ds, GetSprite(pic), x, y);
}

void draw_gui_sprite_flipped(Bitmap *ds, int x, int y, Bitmap *image, BlendMode /*blend_mode*/, int /*alpha*/,
                             GraphicFlip /*flip*/)
{
    DrawGUISprite(ds, image, x, y);
}

int get_adjusted_spritewidth(int spr)
{
    Bitmap *tsp = GetSprite(spr);
    if (tsp == nullptr)
        return 0;
    return tsp->GetWidth();
}

int get_adjusted_spriteheight(int spr)
{
    Bitmap *tsp = GetSprite(spr);
    if (tsp == nullptr)
        return 0;
    return tsp->GetHeight();
}

std::unique_ptr<Bitmap> DrawFontTable(int fontnum, bool only_valid_chars, const FontTableLayout &layout)
{
    if (fontnum < 0 || fontnum >= thisgame.FontCount)
        return nullptr;
    if (layout.CellWidth <= 0 || layout.CellHeight <= 0 || layout.Columns <= 0 || layout.Rows <= 0)
        return nullptr;
    const int first_cell = std::max(0, layout.FirstCell);

    if (!is_font_loaded(fontnum))
    {
        if (!ReloadFont(fontnum))
            return nullptr;
    }

    const std::vector<int> *char_codes = nullptr;
    if (only_valid_chars)
    {
        char_codes = get_font_valid_char_codes(fontnum);
        if (!char_codes)
            return nullptr; // assume that none are valid?
    }

    const Rect bbox = get_font_glyph_bbox(fontnum);
    const int font_y_offset = thisgame.Fonts[fontnum].OffsetY; // hack to avoid OffsetY in the preview table
    const ::Point char_off = ::Point(std::max(0, -bbox.Left), std::max(0, -bbox.Top) - font_y_offset);
    int char_count = 0;
    if (only_valid_chars)
    {
        char_count = static_cast<int>(char_codes->size());
    }
    else
    {
        int first_char = 0;
        int last_char = get_font_topmost_char_code(fontnum);
        char_count = last_char - first_char + 1;
    }

    const int grid_width = layout.Columns * (layout.CellWidth + layout.CellSpaceX) + layout.CellSpaceX;
    const int grid_height = layout.Rows * (layout.CellHeight + layout.CellSpaceY) + layout.CellSpaceY;
    const bool is_shaded_wfn = get_wfn_font_bits_per_pixel(fontnum) > 1;
    std::unique_ptr<Bitmap> tempblock(BitmapHelper::CreateBitmap(grid_width, grid_height, is_shaded_wfn ? 32 : 8));
    tempblock->Fill(0);
    const color_t text_color =
        is_shaded_wfn ? makeacol32(136, 136, 136, 255) : tempblock->GetCompatibleColor(15); // fixed white color
    for (int i = first_cell; i < char_count; ++i)
    {
        const int c = only_valid_chars ? (*char_codes)[i] : i;
        char uchar[Utf8::UtfSz + 1];
        uchar[Utf8::SetChar(c, uchar, sizeof(uchar))] = 0;
        const int char_col = ((i - first_cell) % layout.Columns);
        const int char_row = ((i - first_cell) / layout.Columns);
        wouttextxy(tempblock.get(), layout.DrawX + char_col * (layout.CellWidth + layout.CellSpaceX) + char_off.X,
                   layout.DrawY + char_row * (layout.CellHeight + layout.CellSpaceY) + char_off.Y, fontnum, text_color,
                   uchar);
    }
    return tempblock;
}

std::unique_ptr<Bitmap> DrawFontText(const String &text, int fontnum, const FontTextLayout &layout)
{
    const bool right_to_left = layout.RightToLeft;
    const bool use_outline = layout.UseOutline;
    if (fontnum < 0 || fontnum >= thisgame.FontCount || layout.Width <= 0 || layout.Height <= 0)
        return nullptr;

    if (!is_font_loaded(fontnum))
        ReloadFont(fontnum);

    if (use_outline && (thisgame.Fonts[fontnum].Outline >= 0))
    {
        int outline_font = thisgame.Fonts[fontnum].Outline;
        if (!is_font_loaded(outline_font))
            ReloadFont(outline_font);
    }

    SplitLines lines;
    split_lines(text.GetCStr(), lines, layout.MaxWidth, fontnum);
    if (right_to_left)
    {
        for (size_t rr = 0; rr < lines.Count(); rr++)
        {
            lines[rr].ReverseUTF8();
        }
    }

    const int linespacing = get_font_linespacing(fontnum);
    const bool is_wfn = get_wfn_font_bits_per_pixel(fontnum) > 0;
    const bool use_32bit_preview = is_wfn || (!is_bitmap_font(fontnum) && ShouldAntiAliasText());

    std::unique_ptr<Bitmap> tempblock(
        BitmapHelper::CreateBitmap(layout.Width, layout.Height, use_32bit_preview ? 32 : 8));

    const bool is_shaded_wfn = get_wfn_font_bits_per_pixel(fontnum) > 1;
    const bool has_auto_outline = use_outline && thisgame.Fonts[fontnum].Outline == FONT_OUTLINE_AUTO;

    tempblock->Fill(is_shaded_wfn && has_auto_outline ? makeacol32(85, 85, 85, 255) : 0);

    color_t text_color = use_32bit_preview ? (get_wfn_font_bits_per_pixel(fontnum) > 1 ? makeacol32(136, 136, 136, 255)
                                                                                       : makeacol32(255, 255, 255, 255))
                                           : tempblock->GetCompatibleColor(15); // fixed white color

    color_t outline_color =
        use_32bit_preview ? (is_shaded_wfn && has_auto_outline ? makeacol32(0, 0, 0, 255) : makeacol32(85, 85, 85, 255))
                          : tempblock->GetCompatibleColor(8); // fixed dark grey color
    GUI::DrawTextLinesAligned(tempblock.get(), lines.GetVector(), lines.Count(), fontnum, linespacing, text_color,
                              outline_color, RectWH(layout.TextX, layout.TextY, layout.MaxWidth, layout.FrameHeight),
                              right_to_left ? kAlignTopRight : kAlignTopLeft, false);
    return tempblock;
}

void PrepareGUIDrawing()
{
    GUI::DataVersion = kGameVersion_Current;
    GUI::GameGuiVersion = kGuiVersion_Current;
    GUI::Context.GameColorDepth = thisgame.GetColorDepth();
    GUI::Context.Spriteset = &spriteset;
}

void SetPreviewContents(std::vector<GUIListBox> &list_boxes, std::vector<GUITextBox> &text_boxes)
{
    // Add dummy items to all listboxes, let user preview the fonts
    for (auto &lb : list_boxes)
    {
        lb.AddItem("Sample selected");
        lb.AddItem("Sample item");
        lb.SetSelectedItem(0);
    }
    // Set dummy text to all textboxes, let user preview the fonts
    for (auto &tb : text_boxes)
    {
        tb.SetText("Text Box Contents");
    }
}

std::unique_ptr<Bitmap> DrawGUIImage(GUIMain &gui, int control_alpha)
{
    if ((gui.GetWidth() < 1) || (gui.GetHeight() < 1))
        return nullptr;

    const int width = gui.GetWidth();
    const int height = gui.GetHeight();
    auto final_gui = std::make_unique<Bitmap>(width, height, 32);
    auto final_ctrl = std::make_unique<Bitmap>(width, height, 32);
    std::unique_ptr<Bitmap> main_bmp, ctrl_bmp;
    if (thisgame.BytesPerPixel != 4)
    {
        main_bmp = std::make_unique<Bitmap>(width, height, thisgame.BytesPerPixel * 8);
        ctrl_bmp = std::make_unique<Bitmap>(width, height, thisgame.BytesPerPixel * 8);
    }
    if (thisgame.BytesPerPixel == 1)
        set_palette(palette);

    // Draw parent GUI
    Bitmap *guimain_bmp = (thisgame.BytesPerPixel == 4) ? final_gui.get() : main_bmp.get();
    guimain_bmp->ResetClip();
    guimain_bmp->Clear(guimain_bmp->GetMaskColor());
    gui.DrawSelf(guimain_bmp);
    // Draw controls
    Bitmap *guictrl_bmp = (thisgame.BytesPerPixel == 4) ? final_ctrl.get() : ctrl_bmp.get();
    guictrl_bmp->ResetClip();
    guictrl_bmp->Clear(guictrl_bmp->GetMaskColor());
    gui.DrawControls(guictrl_bmp);

    // Merge drawn parts
    if (thisgame.BytesPerPixel != 4)
    {
        const int old_conv = get_color_conversion();
        set_color_conversion(old_conv | COLORCONV_KEEP_TRANS);
        final_gui->Blit(main_bmp.get());
        final_ctrl->Blit(ctrl_bmp.get());
        set_color_conversion(old_conv);
    }
    if (control_alpha > 0)
    {
        SetBlender(kBlend_Normal, control_alpha);
        final_gui->TransBlendBlt(final_ctrl.get());
    }
    return final_gui;
}
