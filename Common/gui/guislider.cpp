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
#include "gui/guislider.h"

#include <algorithm>

#include "gfx/sprite_cache.h"
#include "gui/guimain.h"
#include "util/field_table.h"
#include "util/stream.h"

namespace AGS
{
namespace Common
{

namespace
{

constexpr FieldRow<GUISliderDef> kGUISliderDefFields[] = {
    Field<&GUISliderDef::MinValue>("MinValue"),
    Field<&GUISliderDef::MaxValue>("MaxValue"),
    Field<&GUISliderDef::Value>("Value"),
    Field<&GUISliderDef::BackgroundImage>("BackgroundImage"),
    Field<&GUISliderDef::HandleImage>("HandleImage"),
    Field<&GUISliderDef::HandleOffset>("HandleOffset"),
    Field<&GUISliderDef::HandleColor>("HandleColor"),
    Field<&GUISliderDef::BorderShadeColor>("BorderShadeColor"),
};
static_assert(FieldsCoverStruct(kGUISliderDefFields), "GUISliderDef: a field has no row in kGUISliderDefFields");

// The bar, the handle and their ranges are computed from the size and the values (UpdateMetrics)
constexpr FieldRow<GUISliderState> kGUISliderStateFields[] = {
    Field<&GUISliderState::IsMousePressed>("IsMousePressed", FieldRole::Transient),
    Field<&GUISliderState::CachedBar>("CachedBar", FieldRole::Derived),
    Field<&GUISliderState::CachedHandle>("CachedHandle", FieldRole::Derived),
    Field<&GUISliderState::HandleRange>("HandleRange", FieldRole::Derived),
    Field<&GUISliderState::HandleGraphRange>("HandleGraphRange", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kGUISliderStateFields), "GUISliderState: a field has no row in kGUISliderStateFields");

} // namespace

FieldTable<GUISliderDef> GUISliderDef::Fields()
{
    return {"GUISliderDef", kGUISliderDefFields};
}

FieldTable<GUISliderState> GUISliderState::Fields()
{
    return {"GUISliderState", kGUISliderStateFields};
}

/* static */ ScriptEventSchema GUISlider::_eventSchema = {{{"OnChange", kSliderEvent_OnChange}}};

GUISlider::GUISlider() : GUIControl(&GUISlider::_eventSchema)
{
    BackgroundColor = 16;
    BorderColor = 15;
}

void GUISlider::SetMinValue(int minval)
{
    if (MinValue != minval)
    {
        MinValue = minval;
        MaxValue = std::max(MinValue, MaxValue);
        Value = Math::Clamp(Value, MinValue, MaxValue);
        MarkChanged();
    }
}

void GUISlider::SetMaxValue(int maxval)
{
    if (MaxValue != maxval)
    {
        MaxValue = maxval;
        MinValue = std::min(MinValue, MaxValue);
        Value = Math::Clamp(Value, MinValue, MaxValue);
        MarkChanged();
    }
}

void GUISlider::SetValue(int value)
{
    value = Math::Clamp(value, MinValue, MaxValue);
    if (Value != value)
    {
        Value = value;
        MarkChanged();
    }
}

void GUISlider::SetBgImage(int image)
{
    if (BackgroundImage != image)
    {
        BackgroundImage = image;
        MarkChanged();
    }
}

void GUISlider::SetHandleImage(int image)
{
    if (HandleImage != image)
    {
        HandleImage = image;
        MarkChanged();
    }
}

void GUISlider::SetHandleOffset(int offset)
{
    if (HandleOffset != offset)
    {
        HandleOffset = offset;
        MarkChanged();
    }
}

void GUISlider::SetHandleColor(int color)
{
    if (HandleColor != color)
    {
        HandleColor = color;
        MarkChanged();
    }
}

void GUISlider::SetBorderShadeColor(int color)
{
    if (BorderShadeColor != color)
    {
        BorderShadeColor = color;
        MarkChanged();
    }
}

bool GUISlider::IsHorizontal() const
{
    return Width > Height;
}

bool GUISlider::IsOverControlImpl(int x, int y, int leeway) const
{
    // check the overall boundary
    if (GUIControl::IsOverControlImpl(x, y, leeway))
        return true;
    // now check the handle too
    return CachedHandle.IsInside(Point(x, y));
}

Rect GUISlider::CalcGraphicRect(bool /*clipped*/)
{
    // Sliders are never clipped as of 3.6.0
    // TODO: precalculate everything on width/height/graphic change!!
    UpdateMetrics();
    const Rect logical = RectWH(0, 0, Width, Height);
    const Rect &bar = CachedBar;
    const Rect &handle = HandleGraphRange;
    return Rect(std::min(std::min(logical.Left, bar.Left), handle.Left),
                std::min(std::min(logical.Top, bar.Top), handle.Top),
                std::max(std::max(logical.Right, bar.Right), handle.Right),
                std::max(std::max(logical.Bottom, bar.Bottom), handle.Bottom));
}

void GUISlider::UpdateMetrics()
{
    // NOTE: be aware that this function may be called while the spriteset is not ready,
    // therefore the following code should account for this possibility.
    // TODO: Perhaps we might use a sprite-metrics-getter interface here instead of a
    // SpriteCache pointer, as we don't need the bitmap itself, only sprite sizes.
    SpriteCache *spriteset = GUI::Context.Spriteset;

    // Test if sprite is available; // TODO: return a placeholder from spriteset instead!
    const int handle_im = ((HandleImage > 0) && spriteset && spriteset->DoesSpriteExist(HandleImage)) ? HandleImage : 0;

    // Depending on slider's orientation, thickness is either Height or Width
    const int thickness = IsHorizontal() ? Height : Width;
    // "thick_f" is the factor for calculating relative element positions
    const int thick_f = thickness / 3; // one third of the control's thickness
    // Bar thickness
    const int bar_thick = thick_f * 2 + 2;

    // Calculate handle size
    Size handle_sz;
    if (handle_im > 0) // handle is a sprite
    {
        handle_sz = Size(get_adjusted_spritewidth(handle_im), get_adjusted_spriteheight(handle_im));
    }
    else // handle is a drawn rectangle
    {
        if (IsHorizontal())
            handle_sz = Size(4 + 1, bar_thick + (thick_f - 1) * 2);
        else
            handle_sz = Size(bar_thick + (thick_f - 1) * 2, 4 + 1);
    }

    // Calculate bar and handle positions
    // FIXME: handle position should be recalculated only from knowing slider ranges and current value
    Rect bar;
    Rect handle;
    int handle_range;
    Rect handle_gfrange;
    if (IsHorizontal()) // horizontal slider
    {
        // Value pos is a coordinate corresponding to current slider's value
        bar = RectWH(1, Height / 2 - thick_f, Width - 1, bar_thick);
        handle_range = Width - 4;
        int value_pos = (int)(((float)(Value - MinValue) * (float)handle_range) / (float)(MaxValue - MinValue));
        handle = RectWH((bar.Left + 2) - (handle_sz.Width / 2) + 1 + value_pos - 2, // x pos, by value
                        bar.Top + (bar.GetHeight() - handle_sz.Height) / 2, // y pos, centering handle around bar
                        handle_sz.Width, handle_sz.Height);
        // add custom handle offset
        handle = Rect::MoveBy(handle, 0, HandleOffset);
        handle_gfrange = Rect((bar.Left + 2) - (handle_sz.Width / 2) + 0 - 1, handle.Top,
                              (bar.Left + 2) - (handle_sz.Width / 2) + handle_range - 1 + (handle_sz.Width - 1),
                              handle.Top + handle_sz.Height - 1);
    }
    // vertical slider
    else
    {
        bar = RectWH(Width / 2 - thick_f, 1, bar_thick, Height - 1);
        handle_range = Height - 4;
        int value_pos = (int)(((float)(MaxValue - Value) * (float)handle_range) / (float)(MaxValue - MinValue));
        handle = RectWH(bar.Left + (bar.GetWidth() - handle_sz.Width) / 2, // x pos, centering handle around bar
                        (bar.Top + 2) - (handle_sz.Height / 2) + 1 + value_pos - 2, // y pos, by value
                        handle_sz.Width, handle_sz.Height);
        // add custom handle offset
        handle = Rect::MoveBy(handle, HandleOffset, 0);
        handle_gfrange =
            Rect(handle.Left, (bar.Top + 2) - (handle_sz.Height / 2) + 0 - 1, handle.Left + handle_sz.Width - 1,
                 (bar.Top + 2) - (handle_sz.Height / 2) + handle_range - 1 + (handle_sz.Height - 1));
    }

    CachedBar = bar;
    CachedHandle = handle;
    HandleRange = std::max(1, handle_range);
    HandleGraphRange = handle_gfrange;
}

void GUISlider::Draw(Bitmap *ds, int x, int y)
{
    assert(GUI::Context.Spriteset);
    SpriteCache &spriteset = *GUI::Context.Spriteset;

    UpdateMetrics();

    Rect bar = Rect::MoveBy(CachedBar, x, y);
    Rect handle = Rect::MoveBy(CachedHandle, x, y);

    if (BackgroundImage > 0)
    {
        // tiled image as slider background
        int x_inc = 0;
        int y_inc = 0;
        if (IsHorizontal())
        {
            x_inc = get_adjusted_spritewidth(BackgroundImage);
            // centre the image vertically
            bar.Top = y + (Height / 2) - get_adjusted_spriteheight(BackgroundImage) / 2;
        }
        else
        {
            y_inc = get_adjusted_spriteheight(BackgroundImage);
            // centre the image horizontally
            bar.Left = x + (Width / 2) - get_adjusted_spritewidth(BackgroundImage) / 2;
        }
        int cx = bar.Left;
        int cy = bar.Top;
        // draw the tiled background image
        do
        {
            draw_gui_sprite(ds, BackgroundImage, cx, cy);
            cx += x_inc;
            cy += y_inc;
            // done as a do..while so that at least one of the image is drawn
        } while ((cx + x_inc <= bar.Right) && (cy + y_inc <= bar.Bottom));
    }
    else
    {
        // normal grey background
        color_t draw_color = ds->GetCompatibleColor(BackgroundColor);
        ds->FillRect(bar, draw_color);
        draw_color = ds->GetCompatibleColor(BorderShadeColor);
        ds->DrawLine(Line(bar.Left, bar.Top, bar.Left, bar.Bottom), draw_color);
        ds->DrawLine(Line(bar.Left, bar.Top, bar.Right, bar.Top), draw_color);
        draw_color = ds->GetCompatibleColor(BorderColor);
        ds->DrawLine(Line(bar.Right, bar.Top + 1, bar.Right, bar.Bottom), draw_color);
        ds->DrawLine(Line(bar.Left, bar.Bottom, bar.Right, bar.Bottom), draw_color);
    }

    // Test if sprite is available; // TODO: return a placeholder from spriteset instead!
    const int handle_im = ((HandleImage > 0) && spriteset.DoesSpriteExist(HandleImage)) ? HandleImage : 0;
    if (handle_im > 0) // handle is a sprite
    {
        draw_gui_sprite(ds, handle_im, handle.Left, handle.Top);
    }
    else // handle is a drawn rectangle
    {
        // normal grey tracker handle
        color_t draw_color = ds->GetCompatibleColor(HandleColor);
        ds->FillRect(handle, draw_color);
        draw_color = ds->GetCompatibleColor(BorderColor);
        ds->DrawLine(Line(handle.Left, handle.Top, handle.Right, handle.Top), draw_color);
        ds->DrawLine(Line(handle.Left, handle.Top, handle.Left, handle.Bottom), draw_color);
        draw_color = ds->GetCompatibleColor(BorderShadeColor);
        ds->DrawLine(Line(handle.Right, handle.Top + 1, handle.Right, handle.Bottom), draw_color);
        ds->DrawLine(Line(handle.Left + 1, handle.Bottom, handle.Right, handle.Bottom), draw_color);
    }
}

void GUISlider::UpdateVisualState()
{
    UpdateMetrics();
    MarkPositionChanged(true, true);
}

void GUISlider::OnContentRectChanged()
{
    UpdateMetrics();
    MarkChanged();
}

bool GUISlider::OnMouseDown()
{
    IsMousePressed = true;
    // lock focus to ourselves
    return true;
}

void GUISlider::OnMouseMove(int mx, int my)
{
    if (!IsMousePressed)
        return;

    Point mp = Space.WorldToLocal(mx, my);

    int value;
    assert(HandleRange > 0);
    if (IsHorizontal())
        value = (int)(((float)(mp.X - 2) * (float)(MaxValue - MinValue)) / (float)HandleRange) + MinValue;
    else
        value = (int)(((float)((Height - mp.Y) - 2) * (float)(MaxValue - MinValue)) / (float)HandleRange) + MinValue;

    value = Math::Clamp(value, MinValue, MaxValue);
    if (value != Value)
    {
        Value = value;
        MarkChanged();
    }
    Activated = true;
}

void GUISlider::OnMouseUp()
{
    IsMousePressed = false;
}

void GUISlider::OnResized()
{
    GUIControl::OnResized();
    UpdateMetrics();
    UpdateGraphicSpace();
}

void GUISlider::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile(in, gui_version);
    MinValue = in->ReadInt32();
    MaxValue = in->ReadInt32();
    Value = in->ReadInt32();
    HandleImage = in->ReadInt32();
    HandleOffset = in->ReadInt32();
    BackgroundImage = in->ReadInt32();

    // Reset dynamic values
    CachedBar = Rect();
    CachedHandle = Rect();
    HandleRange = 0;
    // Clamp value range, in case the data is wrong
    MaxValue = std::max(MinValue, MaxValue);
    MinValue = std::min(MinValue, MaxValue);
    Value = Math::Clamp(Value, MinValue, MaxValue);

    //UpdateMetrics();
    //UpdateGraphicSpace(); // can't do here, because sprite infos may not be loaded yet
}

void GUISlider::ReadFromFile_Ext363(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile_Ext363(in, gui_version);

    HandleColor = in->ReadInt32();
    BorderShadeColor = in->ReadInt32();
    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();
    in->ReadInt32();
}

void GUISlider::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    GUIControl::ReadFromSavegame(in, svg_ver);
    BackgroundImage = in->ReadInt32();
    HandleImage = in->ReadInt32();
    HandleOffset = in->ReadInt32();
    MinValue = in->ReadInt32();
    MaxValue = in->ReadInt32();
    Value = in->ReadInt32();

    if (svg_ver >= kGuiSvgVersion_40026)
    {
        HandleColor = in->ReadInt32();
        BorderShadeColor = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
    }
    else
    {
        SetDefaultLooksFor363();
    }

    // Reset dynamic values
    CachedBar = Rect();
    CachedHandle = Rect();
    HandleRange = 0;
    // Clamp value range, in case the data is wrong
    MaxValue = std::max(MinValue, MaxValue);
    MinValue = std::min(MinValue, MaxValue);
    Value = Math::Clamp(Value, MinValue, MaxValue);

    UpdateMetrics();
    UpdateGraphicSpace();
}

void GUISlider::WriteToSavegame(Stream *out) const
{
    GUIControl::WriteToSavegame(out);
    out->WriteInt32(BackgroundImage);
    out->WriteInt32(HandleImage);
    out->WriteInt32(HandleOffset);
    out->WriteInt32(MinValue);
    out->WriteInt32(MaxValue);
    out->WriteInt32(Value);
    // kGuiSvgVersion_40026
    out->WriteInt32(HandleColor);
    out->WriteInt32(BorderShadeColor);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);
    out->WriteInt32(0);
}

void GUISlider::SetDefaultLooksFor363()
{
    Flags |= kGUICtrl_SolidBack | kGUICtrl_ShowBorder;
    BorderWidth = 1;
    BackgroundColor = 16;
    BorderColor = 15;
    HandleColor = 7;
    BorderShadeColor = 8;
    UpdateControlRect();
}

void GUISlider::OnSpriteUpdate(int sprite_num)
{
    if (BackgroundImage == sprite_num || HandleImage == sprite_num)
        MarkChanged();
}

} // namespace Common
} // namespace AGS
