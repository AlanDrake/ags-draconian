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
#include "gui/guitextbasedcontrol.h"

#include "util/field_table.h"

namespace AGS
{
namespace Common
{

namespace
{

constexpr FieldRow<GUITextStyleDef> kGUITextStyleDefFields[] = {
    Field<&GUITextStyleDef::Font>("Font"),
    Field<&GUITextStyleDef::TextColor>("TextColor"),
    Field<&GUITextStyleDef::TextOutlineColor>("TextOutlineColor"),
    Field<&GUITextStyleDef::TextAlignment>("TextAlignment"),
};
static_assert(FieldsCoverStruct(kGUITextStyleDefFields),
              "GUITextStyleDef: a field has no row in kGUITextStyleDefFields");

// The text as it is drawn: computed from the control's text, its flags and the translation
constexpr FieldRow<GUITextStyleState> kGUITextStyleStateFields[] = {
    Field<&GUITextStyleState::TextToDraw>("TextToDraw", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kGUITextStyleStateFields),
              "GUITextStyleState: a field has no row in kGUITextStyleStateFields");

constexpr FieldRow<GUITextDef> kGUITextDefFields[] = {
    Field<&GUITextDef::Text>("Text"),
};
static_assert(FieldsCoverStruct(kGUITextDefFields), "GUITextDef: a field has no row in kGUITextDefFields");

} // namespace

FieldTable<GUITextStyleDef> GUITextStyleDef::Fields()
{
    return {"GUITextStyleDef", kGUITextStyleDefFields};
}

FieldTable<GUITextStyleState> GUITextStyleState::Fields()
{
    return {"GUITextStyleState", kGUITextStyleStateFields};
}

FieldTable<GUITextDef> GUITextDef::Fields()
{
    return {"GUITextDef", kGUITextDefFields};
}

GUITextBasedControl::GUITextBasedControl(const ScriptEventSchema *schema) : GUIControl(schema) {}

void GUITextBasedControl::SetFont(int font)
{
    if (Font != font)
    {
        Font = font;
        OnTextFontChanged();
        MarkChanged();
    }
}

void GUITextBasedControl::SetTextColor(int color)
{
    if (TextColor != color)
    {
        TextColor = color;
        OnTextColorChanged();
        MarkChanged();
    }
}

void GUITextBasedControl::SetTextOutlineColor(int color)
{
    if (TextOutlineColor != color)
    {
        TextOutlineColor = color;
        OnTextColorChanged();
        MarkChanged();
    }
}

void GUITextBasedControl::SetTextAlignment(FrameAlignment align)
{
    if (TextAlignment != align)
    {
        TextAlignment = align;
        MarkChanged();
    }
}

GUITextFieldControl::GUITextFieldControl(const ScriptEventSchema *schema) : GUITextBasedControl(schema) {}

void GUITextFieldControl::SetText(const String &text)
{
    if (text == Text)
        return;
    Text = text;
    OnTextChanged();
    MarkChanged();
}

} // namespace Common
} // namespace AGS
