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
#include "gui/guilabel.h"

#include <algorithm>

#include "font/fonts.h"
#include "game/game_version.h"
#include "gui/guimain.h"
#include "util/field_table.h"
#include "util/stream.h"
#include "util/string_utils.h"

namespace AGS
{
namespace Common
{

namespace
{

// The macros that the text holds: found in the text whenever it is set (OnTextChanged)
constexpr FieldRow<GUILabelState> kGUILabelStateFields[] = {
    Field<&GUILabelState::TextMacro>("TextMacro", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kGUILabelStateFields), "GUILabelState: a field has no row in kGUILabelStateFields");

} // namespace

FieldTable<GUILabelState> GUILabelState::Fields()
{
    return {"GUILabelState", kGUILabelStateFields};
}

GUILabel::GUILabel() : GUITextFieldControl(&ScriptEventTable::DefaultSchema()) {}

Rect GUILabel::CalcGraphicRect(bool clipped)
{
    if (clipped)
        return RectWH(0, 0, Width, Height);

    // TODO: need to find a way to text position, or there'll be some repetition
    // have to precache text and size on some events:
    // - translation change
    // - macro value change (overhotspot etc)
    Rect rc = RectWH(0, 0, Width, Height);
    if (PrepareTextToDraw() == 0)
        return rc;
    const int linespacing = get_font_linespacing(Font);
    const bool limit_by_label_frame = true;
    Rect text_rc = GUI::CalcTextGraphicalRect(Lines.GetVector(), Lines.Count(), Font, linespacing, InnerRect,
                                              (FrameAlignment)TextAlignment, limit_by_label_frame);
    return SumRects(rc, text_rc);
}

void GUILabel::Draw(Bitmap *ds, int x, int y)
{
    DrawControlFrame(ds, x, y);

    // TODO: need to find a way to cache text prior to drawing;
    // but that will require to update all gui controls when translation is changed in game
    if (PrepareTextToDraw() == 0)
        return;

    const color_t text_color = ds->GetCompatibleColor(TextColor);
    const color_t outline_color = ds->GetCompatibleColor(TextOutlineColor);
    const int linespacing = get_font_linespacing(Font);
    const bool limit_by_label_frame = true;
    const Rect lines_rect = Rect::MoveBy(InnerRect, x, y);
    if (limit_by_label_frame && GUI::Options.ClipControls)
        ds->SetClip(lines_rect);
    GUI::DrawTextLinesAligned(ds, Lines.GetVector(), Lines.Count(), Font, linespacing, text_color, outline_color,
                              lines_rect, (FrameAlignment)TextAlignment, limit_by_label_frame);
}

void GUILabel::OnTextChanged()
{
    // Check for macros within text
    TextMacro = GUI::FindLabelMacros(Text);
}

void GUILabel::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile(in, gui_version);

    Text = StrUtil::ReadString(in);
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    TextAlignment = (FrameAlignment)in->ReadInt32();

    if (TextColor == 0)
        TextColor = 16; // FIXME: adjust this using GetStandardColor where is safe to access GuiContext

    TextMacro = GUI::FindLabelMacros(Text);
}

void GUILabel::ReadFromFile_Ext363(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile_Ext363(in, gui_version);

    TextOutlineColor = in->ReadInt32();
    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();
}

void GUILabel::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    GUIControl::ReadFromSavegame(in, svg_ver);
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    Text = StrUtil::ReadString(in);
    TextAlignment = (FrameAlignment)in->ReadInt32();

    if (svg_ver >= kGuiSvgVersion_40027)
    {
        TextOutlineColor = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
    }
    else
    {
        SetDefaultLooksFor363();
    }

    TextMacro = GUI::FindLabelMacros(Text);
}

void GUILabel::WriteToSavegame(Stream *out) const
{
    GUIControl::WriteToSavegame(out);
    out->WriteInt32(Font);
    out->WriteInt32(TextColor);
    StrUtil::WriteString(Text, out);
    out->WriteInt32(TextAlignment);
    // kGuiSvgVersion_40027
    out->WriteInt32(TextOutlineColor);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);
}

void GUILabel::SetDefaultLooksFor363()
{
    TextOutlineColor = 16;
}

} // namespace Common
} // namespace AGS
