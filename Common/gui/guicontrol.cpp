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
#include "gui/guicontrol.h"

#include "gui/guimain.h"
#include "util/common.h" // quit // FIXME: don't use quit here!!
#include "util/field_table.h"
#include "util/stream.h"

namespace AGS
{
namespace Common
{

namespace
{

constexpr FieldRow<GUIControlDef> kGUIControlDefFields[] = {
    Field<&GUIControlDef::ParentID>("ParentID", FieldRole::FromDefinition),
    Field<&GUIControlDef::Flags>("Flags"),
    Field<&GUIControlDef::BackgroundColor>("BackgroundColor"),
    Field<&GUIControlDef::BorderColor>("BorderColor"),
    Field<&GUIControlDef::BorderWidth>("BorderWidth"),
    Field<&GUIControlDef::PaddingX>("PaddingX"),
    Field<&GUIControlDef::PaddingY>("PaddingY"),
};
static_assert(FieldsCoverStruct(kGUIControlDefFields), "GUIControlDef: a field has no row in kGUIControlDefFields");

// InnerRect is computed from the size, the border and the padding (UpdateControlRect)
constexpr FieldRow<GUIControlState> kGUIControlStateFields[] = {
    Field<&GUIControlState::InnerRect>("InnerRect", FieldRole::Derived),
    Field<&GUIControlState::Activated>("Activated"),
};
static_assert(FieldsCoverStruct(kGUIControlStateFields),
              "GUIControlState: a field has no row in kGUIControlStateFields");

} // namespace

FieldTable<GUIControlDef> GUIControlDef::Fields()
{
    return {"GUIControlDef", kGUIControlDefFields};
}

FieldTable<GUIControlState> GUIControlState::Fields()
{
    return {"GUIControlState", kGUIControlStateFields};
}

GUIControl::GUIControl(const ScriptEventSchema *schema) : GUIObject(schema)
{
    UpdateControlRect();
}

void GUIControl::SetParentID(int parent_id)
{
    ParentID = parent_id;
}

bool GUIControl::IsOverControl(int x, int y, int leeway) const
{
    Point at = Space.WorldToLocal(x, y);
    return IsOverControlImpl(at.X, at.Y, leeway);
}

bool GUIControl::IsOverControlImpl(int x, int y, int leeway) const
{
    return RectWH(-leeway, -leeway, Width + leeway, Height + leeway).IsInside(Point(x, y));
}

void GUIControl::SetClickable(bool on)
{
    if (on != ((Flags & kGUICtrl_Clickable) != 0))
    {
        Flags = (Flags & ~kGUICtrl_Clickable) | kGUICtrl_Clickable * on;
        MarkStateChanged(false, false); // update cursor-over-control only
    }
}

void GUIControl::SetEnabled(bool on)
{
    if (on != ((Flags & kGUICtrl_Enabled) != 0))
    {
        Flags = (Flags & ~kGUICtrl_Enabled) | kGUICtrl_Enabled * on;
        MarkStateChanged(true, true); // may change looks, and update cursor-over-control
    }
}

void GUIControl::SetTranslated(bool on)
{
    if (on != ((Flags & kGUICtrl_Translated) != 0))
    {
        Flags = (Flags & ~kGUICtrl_Translated) | kGUICtrl_Translated * on;
        MarkChanged();
    }
}

void GUIControl::SetVisible(bool on)
{
    if (on != ((Flags & kGUICtrl_Visible) != 0))
    {
        Flags = (Flags & ~kGUICtrl_Visible) | kGUICtrl_Visible * on;
        MarkStateChanged(false, true); // for software mode, and to update cursor-over-control
    }
}

void GUIControl::SetShowBorder(bool on)
{
    if (on != ((Flags & kGUICtrl_ShowBorder) != 0))
    {
        Flags = (Flags & ~kGUICtrl_ShowBorder) | kGUICtrl_ShowBorder * on;
        UpdateControlRect();
    }
}

void GUIControl::SetSolidBackground(bool on)
{
    if (on != ((Flags & kGUICtrl_SolidBack) != 0))
    {
        Flags = (Flags & ~kGUICtrl_SolidBack) | kGUICtrl_SolidBack * on;
        MarkChanged();
    }
}

void GUIControl::SetBackColor(int color)
{
    if (BackgroundColor != color)
    {
        BackgroundColor = color;
        OnColorsChanged();
    }
}

void GUIControl::SetBorderColor(int color)
{
    if (BorderColor != color)
    {
        BorderColor = color;
        OnColorsChanged();
    }
}

void GUIControl::SetBorderWidth(int border_width)
{
    border_width = std::max(0, border_width);
    if (BorderWidth != border_width)
    {
        BorderWidth = border_width;
        UpdateControlRect();
    }
}

void GUIControl::SetPaddingX(int padding_x)
{
    padding_x = std::max(0, padding_x);
    if (PaddingX != padding_x)
    {
        PaddingX = padding_x;
        UpdateControlRect();
    }
}

void GUIControl::SetPaddingY(int padding_y)
{
    padding_y = std::max(0, padding_y);
    if (PaddingY != padding_y)
    {
        PaddingY = padding_y;
        UpdateControlRect();
    }
}

void GUIControl::SetActivated(bool on)
{
    Activated = on;
}

void GUIControl::UpdateVisualState()
{
    UpdateControlRect();
    UpdateGraphicSpace();
    MarkPositionChanged(true, true);
}

void GUIControl::UpdateDerivedValues()
{
    UpdateControlRect();
    GUIObject::UpdateDerivedValues();
}

void GUIControl::OnColorsChanged()
{
    MarkChanged();
}

void GUIControl::OnContentRectChanged()
{
    MarkChanged();
}

void GUIControl::OnResized()
{
    UpdateControlRect();
    UpdateGraphicSpace();
    MarkPositionChanged(true, false);
}

void GUIControl::DrawControlFrame(Bitmap *ds, int x, int y)
{
    const int bg_color = ds->GetCompatibleColor(BackgroundColor);
    const int border_color = ds->GetCompatibleColor(BorderColor);
    const int border_width = BorderWidth;

    if (IsSolidBackground())
    {
        ds->FillRect(RectWH(x, y, Width, Height), bg_color);
    }

    if (IsShowBorder())
    {
        for (int i = 0; i < border_width; ++i)
        {
            ds->DrawRect(RectWH(x + i, y + i, Width - i * 2, Height - i * 2), border_color);
        }
    }
}

void GUIControl::UpdateControlRect()
{
    // Always count border width, even if the border is not shown.
    // This is both compatible with the pre-3.6.3 engine behavior, and helps to keep
    // control contents on the same place if border is being toggled between visible
    // and not visible at runtime for a "focused control" visual effect.
    InnerRect = RectWH(BorderWidth + PaddingX, BorderWidth + PaddingY, Width - BorderWidth * 2 - PaddingX * 2,
                       Height - BorderWidth * 2 - PaddingY * 2);

    OnContentRectChanged();
}

void GUIControl::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    Flags = in->ReadInt32();
    X = in->ReadInt32();
    Y = in->ReadInt32();
    Width = in->ReadInt32();
    Height = in->ReadInt32();
    ZOrder = in->ReadInt32();
    ScriptName.Read(in);

    // Old-style events table (will be converted to new-style)
    uint32_t evt_count = static_cast<uint32_t>(in->ReadInt32());
    for (uint32_t i = 0; i < evt_count; ++i)
    {
        Events.SetHandler(i, String::FromStream(in));
    }

    //UpdateGraphicSpace(); // can't do here, because sprite infos may not be loaded yet
    UpdateControlRect();
}

void GUIControl::ReadFromFile_Ext363(Common::Stream *in, GuiVersion gui_version)
{
    BackgroundColor = in->ReadInt32();
    BorderColor = in->ReadInt32();
    BorderWidth = in->ReadInt32();
    PaddingX = in->ReadInt32();
    PaddingY = in->ReadInt32();
    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();
    in->ReadInt32();

    UpdateControlRect();
}

} // namespace Common
} // namespace AGS
