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
// Implementation from acgui.h and acgui.cpp specific to Engine runtime
//
//=============================================================================
#include <cctype>

#include "debug/debugger.h"
#include "font/fonts.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/lib/string.h"
#include "game/system.h"
#include "game/translation.h"
#include "game/ui/gui.h"
#include "gfx/bitmap.h"
#include "gfx/blender.h"
#include "gfx/sprite_cache.h"

using namespace AGS::Common;

//=============================================================================
// Engine-specific implementation split out of acgui.cpp
//=============================================================================

int get_adjusted_spritewidth(int spr)
{
    return Game::Current().SpriteInfos[spr].Width;
}

int get_adjusted_spriteheight(int spr)
{
    return Game::Current().SpriteInfos[spr].Height;
}

void set_eip_guiobj(int eip)
{
    eip_guiobj = eip;
}

namespace AGS
{
namespace Common
{

String GUI::ApplyTextDirection(const String &text)
{
    const bool rtl_mode = Game::Current().Options[OPT_RIGHTLEFTWRITE] != 0;
    return StrUtil::ApplyTextDirection(text, rtl_mode);
}

String GUI::TransformTextForDrawing(const String &text, bool translate, bool apply_direction)
{
    String res_text = translate ? get_translation(text.GetCStr()) : text;
    if (translate && apply_direction)
        res_text = ApplyTextDirection(res_text);
    return res_text;
}

size_t GUI::SplitLinesForDrawing(const String &text, bool is_translated, SplitLines &lines, int font, int width,
                                 size_t max_lines)
{
    // Use the engine's word wrap tool, to have RTL writing and other features
    const char *draw_text = skip_voiceover_token(text.GetCStr());
    return break_up_text_into_lines(draw_text, is_translated, lines, width, font);
}

void GUIControl::MarkChanged()
{
    Changed = true;
    if (ParentID >= 0)
        Game::Current().Guis[ParentID].MarkControlChanged();
}

void GUIControl::MarkVisualStateChanged()
{
    if (ParentID >= 0)
        Game::Current().Guis[ParentID].MarkControlChanged();
}

void GUIControl::MarkPositionChanged(bool self_changed, bool transform_changed)
{
    Changed |= self_changed || (transform_changed && GUI::Context.SoftwareRender);
    if (ParentID >= 0)
        Game::Current().Guis[ParentID].NotifyControlPosition();
}

void GUIControl::MarkStateChanged(bool self_changed, bool parent_changed)
{
    Changed |= self_changed;
    if (ParentID >= 0)
        Game::Current().Guis[ParentID].NotifyControlState(ID, self_changed || parent_changed);
}

int GUILabel::PrepareTextToDraw()
{
    const bool is_translated = (Flags & kGUICtrl_Translated) != 0;
    TextToDraw = GUI::ResolveMacroTokens(is_translated ? get_translation(Text.GetCStr()) : Text);
    return GUI::SplitLinesForDrawing(TextToDraw, is_translated, Lines, Font, InnerRect.GetWidth());
}

void GUITextBox::DrawTextBoxContents(Bitmap *ds, int x, int y)
{
    TextToDraw = Text;
    bool reverse = false;
    // Text boxes input is never "translated" in regular sense,
    // but they use this flag to apply text direction
    if ((GUI::Options.ApplyTextDirection) && ((Flags & kGUICtrl_Translated) != 0))
    {
        TextToDraw = GUI::ApplyTextDirection(Text);
        reverse = Game::Current().Options[OPT_RIGHTLEFTWRITE] != 0;
    }

    const FrameAlignment text_align = TextAlignment;

    // Cursor is drawn only if textbox is currently enabled
    const bool draw_cursor = GUI::IsGUIEnabled(this);
    const int cursor_width = 5;
    const int offset_left = draw_cursor && reverse ? (cursor_width + 3) : 0;
    const int offset_right = draw_cursor && !reverse ? (cursor_width + 3) : 0;

    color_t text_color = ds->GetCompatibleColor(TextColor);
    Rect text_rc =
        GUI::CalcTextPosition(TextToDraw, Font,
                              RectWH(InnerRect.Left + x + offset_left, InnerRect.Top + y,
                                     InnerRect.GetWidth() - offset_left - offset_right, InnerRect.GetHeight()),
                              text_align);
    wouttext_outline(ds, text_rc.Left, text_rc.Top, Font, text_color, TextToDraw.GetCStr());

    // Draw cursor
    if (draw_cursor)
    {
        int draw_at_x = reverse ? text_rc.Left - 3 - cursor_width : text_rc.Right + 3;
        int draw_at_y = text_rc.Top + get_font_height(Font) - 1;
        ds->DrawRect(Rect(draw_at_x, draw_at_y, draw_at_x + cursor_width, draw_at_y), text_color);
    }
}

void GUIListBox::PrepareTextToDraw(const String &text)
{
    TextToDraw =
        GUI::TransformTextForDrawing(text, (Flags & kGUICtrl_Translated) != 0, (GUI::Options.ApplyTextDirection));
}

void GUIButton::PrepareTextToDraw()
{
    if (IsWrapText())
    {
        TextToDraw = Text;
        GUI::SplitLinesForDrawing(Text, (Flags & kGUICtrl_Translated) != 0, Lines, Font, InnerRect.GetWidth());
    }
    else
    {
        TextToDraw =
            GUI::TransformTextForDrawing(Text, (Flags & kGUICtrl_Translated) != 0, (GUI::Options.ApplyTextDirection));
    }
}

} // namespace Common
} // namespace AGS
