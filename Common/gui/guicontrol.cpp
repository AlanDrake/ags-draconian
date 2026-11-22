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

#include "gfx/gfx_def.h"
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

void GUIControl::SetPaddingX(int padx)
{
    padx = std::max(0, padx);
    if (PaddingX != padx)
    {
        PaddingX = padx;
        UpdateControlRect();
    }
}

void GUIControl::SetPaddingY(int pady)
{
    pady = std::max(0, pady);
    if (PaddingY != pady)
    {
        PaddingY = pady;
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

void GUIControl::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    // Properties
    Flags = in->ReadInt32();
    X = in->ReadInt32();
    Y = in->ReadInt32();
    Width = in->ReadInt32();
    Height = in->ReadInt32();
    ZOrder = in->ReadInt32();
    // Dynamic state
    Activated = in->ReadBool() ? 1 : 0;

    Opacity = in->ReadInt32();
    if (svg_ver < kGuiSvgVersion_40034)
    {
        Opacity = GfxDef::LegacyTrans255ToAlpha255(Opacity);
    }
    // valid since kGuiSvgVersion_40026
    BackgroundColor = in->ReadInt32();
    BorderColor = in->ReadInt32();
    BorderWidth = in->ReadInt32();
    if (svg_ver >= kGuiSvgVersion_40026)
    {
        PaddingX = in->ReadInt32();
        PaddingY = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
    }
    // NOTE: bw-compat frame properties have to be assigned by each control type separately

    if (svg_ver >= kGuiSvgVersion_40016)
    {
        BlendMode = static_cast<Common::BlendMode>(in->ReadInt32());
        // Reserved for colour options
        in->ReadInt32(); // colour flags
        in->ReadInt32(); // tint rgb + s
        in->ReadInt32(); // tint light (or light level)
        // Reserved for transform options
        in->ReadInt32();             // sprite transform flags1
        in->ReadInt32();             // sprite transform flags2
        Scale.X = in->ReadFloat32(); // transform scale x
        Scale.Y = in->ReadFloat32(); // transform scale y
        in->ReadInt32();             // transform skew x
        in->ReadInt32();             // transform skew y
        Rotation = in->ReadInt32();  // transform rotate
        in->ReadInt32();             // sprite pivot x
        in->ReadInt32();             // sprite pivot y
        in->ReadInt32();             // sprite anchor x
        in->ReadInt32();             // sprite anchor y
    }
    else
    {
        Rotation = 0.f;
        Scale = Pointf(1.f, 1.f);
    }

    if (svg_ver >= kGuiSvgVersion_40018)
    {
        ShaderID = in->ReadInt32();
        ShaderHandle = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
    }
    else
    {
        ShaderID = 0;
        ShaderHandle = 0;
    }

    UpdateControlRect();
    UpdateGraphicSpace();
    MarkChanged();
}

void GUIControl::WriteToSavegame(Stream *out) const
{
    // Properties
    out->WriteInt32(Flags);
    out->WriteInt32(X);
    out->WriteInt32(Y);
    out->WriteInt32(Width);
    out->WriteInt32(Height);
    out->WriteInt32(ZOrder);
    // Dynamic state
    out->WriteBool(Activated != 0);
    // since 3.6.0.23
    out->WriteInt32(Opacity);
    // valid since kGuiSvgVersion_40026
    out->WriteInt32(BackgroundColor);
    out->WriteInt32(BorderColor);
    out->WriteInt32(BorderWidth);
    // kGuiSvgVersion_40026
    out->WriteInt32(PaddingX);
    out->WriteInt32(PaddingY);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);
    out->WriteInt32(0);
    // kGuiSvgVersion_40016
    out->WriteInt32(BlendMode);
    // Reserved for colour options
    out->WriteInt32(0); // colour flags
    out->WriteInt32(0); // tint rgb + s
    out->WriteInt32(0); // tint light (or light level)
    // Reserved for transform options
    out->WriteInt32(0);         // sprite transform flags1
    out->WriteInt32(0);         // sprite transform flags2
    out->WriteFloat32(Scale.X); // transform scale x
    out->WriteFloat32(Scale.Y); // transform scale y
    out->WriteInt32(0);         // transform skew x
    out->WriteInt32(0);         // transform skew y
    out->WriteInt32(Rotation);  // transform rotate
    out->WriteInt32(0);         // sprite pivot x
    out->WriteInt32(0);         // sprite pivot y
    out->WriteInt32(0);         // sprite anchor x
    out->WriteInt32(0);         // sprite anchor y
    // kGuiSvgVersion_40018
    out->WriteInt32(ShaderID);
    out->WriteInt32(ShaderHandle);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
}

} // namespace Common
} // namespace AGS
