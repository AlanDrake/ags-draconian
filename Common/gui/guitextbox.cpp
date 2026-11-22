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
#include "gui/guitextbox.h"

#include "font/fonts.h"
#include "gui/guimain.h"
#include "util/field_table.h"
#include "util/keycode.h"
#include "util/stream.h"
#include "util/string_utils.h"
#include "util/utf8.h"

namespace AGS
{
namespace Common
{

namespace
{

// The game file gives the flags, and nothing changes them during play
constexpr FieldRow<GUITextBoxDef> kGUITextBoxDefFields[] = {
    Field<&GUITextBoxDef::TextBoxFlags>("TextBoxFlags", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kGUITextBoxDefFields), "GUITextBoxDef: a field has no row in kGUITextBoxDefFields");

} // namespace

FieldTable<GUITextBoxDef> GUITextBoxDef::Fields()
{
    return {"GUITextBoxDef", kGUITextBoxDefFields};
}

/* static */ ScriptEventSchema GUITextBox::_eventSchema = {{{"OnActivate", kTextBoxEvent_OnActivate}}};

GUITextBox::GUITextBox() : GUITextFieldControl(&GUITextBox::_eventSchema)
{
    Flags |= kGUICtrl_ShowBorder;
    PaddingX = 1;
    PaddingY = 1;
    UpdateControlRect();
}

Rect GUITextBox::CalcGraphicRect(bool clipped)
{
    if (clipped)
        return RectWH(0, 0, Width, Height);

    // TODO: need to find a way to cache text position, or there'll be some repetition
    Rect rc = RectWH(0, 0, Width, Height);
    Point text_at(1 + 1, 1 + 1);
    Rect text_rc = GUI::CalcTextGraphicalRect(Text, Font, text_at);
    if (GUI::IsGUIEnabled(this))
    {
        // add a cursor
        Rect cur_rc = RectWH(text_rc.Right + 3, 1 + get_font_height(Font), 5, 1);
        text_rc = SumRects(text_rc, cur_rc);
    }
    return SumRects(rc, text_rc);
}

void GUITextBox::Draw(Bitmap *ds, int x, int y)
{
    DrawControlFrame(ds, x, y);
    DrawTextBoxContents(ds, x, y);
}

// TODO: a shared utility function
static void Backspace(String &text)
{
    const char *ptr_end = text.GetCStr() + text.GetLength();
    const char *ptr_prev = Utf8::BackOneChar(ptr_end, text.GetCStr());
    text.ClipRight(ptr_end - ptr_prev);
}

bool GUITextBox::OnKeyPress(const KeyInput &ki)
{
    switch (ki.Key)
    {
    case eAGSKeyCodeReturn: Activated = true; return true;
    case eAGSKeyCodeBackspace:
        Backspace(Text);
        MarkChanged();
        return true;
    default: break;
    }

    if (ki.UChar == 0)
        return false; // not a textual event, don't handle

    Text.Append(ki.Text);
    // if the new string is too long, remove the new character
    if (get_text_width(Text.GetCStr(), Font) > (Width - (6 + 5)))
        Backspace(Text);
    MarkChanged();
    return true;
}

void GUITextBox::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile(in, gui_version);
    Text = StrUtil::ReadString(in);
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    TextBoxFlags = in->ReadInt32();

    if (TextColor == 0)
        TextColor = 16; // FIXME: adjust this using GetStandardColor where is safe to access GuiContext
}

void GUITextBox::ReadFromFile_Ext363(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile_Ext363(in, gui_version);

    TextAlignment = static_cast<FrameAlignment>(in->ReadInt32());
    TextOutlineColor = in->ReadInt32();
    in->ReadInt32(); // reserved
    in->ReadInt32();
}

void GUITextBox::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    GUIControl::ReadFromSavegame(in, svg_ver);
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    Text = StrUtil::ReadString(in);
    TextBoxFlags = in->ReadInt32();

    if (svg_ver >= kGuiSvgVersion_40026)
    {
        TextAlignment = static_cast<FrameAlignment>(in->ReadInt32());
        // valid since kGuiSvgVersion_40027
        TextOutlineColor = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
    }
    else
    {
        SetDefaultLooksFor363();
    }
}

void GUITextBox::WriteToSavegame(Stream *out) const
{
    GUIControl::WriteToSavegame(out);
    out->WriteInt32(Font);
    out->WriteInt32(TextColor);
    StrUtil::WriteString(Text, out);
    out->WriteInt32(TextBoxFlags);
    // kGuiSvgVersion_40026
    out->WriteInt32(TextAlignment);
    // valid since kGuiSvgVersion_40027
    out->WriteInt32(TextOutlineColor);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
}

void GUITextBox::SetDefaultLooksFor363()
{
    if ((TextBoxFlags & kTextBox_ShowBorder) != 0)
        Flags |= kGUICtrl_ShowBorder;
    BorderColor = TextColor;
    BorderWidth = 1;
    PaddingX = 1;
    PaddingY = 1;
    TextOutlineColor = 16;
    UpdateControlRect();
}

} // namespace Common
} // namespace AGS
