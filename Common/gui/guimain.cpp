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
#include "gui/guimain.h"

#include <algorithm>

#include "data/data_helpers.h"
#include "debug/out.h"
#include "font/fonts.h"
#include "game/game_version.h"
#include "gfx/gfx_def.h"
#include "gfx/sprite_cache.h"
#include "gui/guibutton.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "gui/guilistbox.h"
#include "gui/guislider.h"
#include "gui/guitextbox.h"
#include "util/common.h"
#include "util/field_table.h"
#include "util/stream.h"
#include "util/string_compat.h"
#include "util/string_utils.h"

// A special value of MouseOverControl: a mouse button is held pressed on a control (MouseDownControl),
// which has taken over the mouse until the button is released
#define MOVER_MOUSEDOWNLOCKED -4000

namespace AGS
{
namespace Common
{

GuiOptions GUI::Options;
GuiContext GUI::Context;

namespace
{

// ControlRefs: a list of pairs, which has no value operations yet, so an opaque row; the game file gives it
// (ReadFromFile) and RebuildArray links the GUI to its controls by it
constexpr FieldRow<GUIDef> kGUIDefFields[] = {
    Field<&GUIDef::BackgroundColor>("BackgroundColor"),
    Field<&GUIDef::BackgroundImage>("BackgroundImage"),
    Field<&GUIDef::ForegroundColor>("ForegroundColor"),
    Field<&GUIDef::Padding>("Padding"),
    Field<&GUIDef::PopupStyle>("PopupStyle"),
    Field<&GUIDef::PopupAtMouseY>("PopupAtMouseY"),
    Field<&GUIDef::Flags>("Flags"),
    OpaqueField<&GUIDef::ControlRefs>("ControlRefs"),
};
static_assert(FieldsCoverStruct(kGUIDefFields), "GUIDef: a field has no row in kGUIDefFields");

// Controls: pointers to the controls that ControlRefs names (RebuildArray), an opaque row; ControlDrawOrder is
// computed from the controls' z-order (ResortZOrder)
constexpr FieldRow<GUIState> kGUIStateFields[] = {
    Field<&GUIState::WasFocused>("WasFocused", FieldRole::Transient),
    Field<&GUIState::HighlightControl>("HighlightControl", FieldRole::Transient),
    Field<&GUIState::MouseOverControl>("MouseOverControl"),
    Field<&GUIState::MouseDownControl>("MouseDownControl"),
    Field<&GUIState::MouseWasAt>("MouseWasAt"),
    Field<&GUIState::ControlsChanged>("ControlsChanged", FieldRole::Transient),
    Field<&GUIState::IsPolling>("IsPolling", FieldRole::Transient),
    OpaqueField<&GUIState::Controls>("Controls"),
    Field<&GUIState::ControlDrawOrder>("ControlDrawOrder", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kGUIStateFields), "GUIState: a field has no row in kGUIStateFields");

} // namespace

FieldTable<GUIDef> GUIDef::Fields()
{
    return {"GUIDef", kGUIDefFields};
}

FieldTable<GUIState> GUIState::Fields()
{
    return {"GUIState", kGUIStateFields};
}

/* static */ ScriptEventSchema GUIMain::_eventSchema = {{{"OnClick", kGUIEvent_OnClick}}};

GUIMain::GUIMain() : GUIObject(&GUIMain::_eventSchema) {}

void GUIMain::SetBgColor(int color)
{
    if (BackgroundColor != color)
    {
        BackgroundColor = color;
        MarkChanged();
    }
}

void GUIMain::SetFgColor(int color)
{
    if (ForegroundColor != color)
    {
        ForegroundColor = color;
        MarkChanged();
    }
}

void GUIMain::SetBgImage(int image)
{
    if (BackgroundImage != image)
    {
        BackgroundImage = image;
        MarkChanged();
    }
}

void GUIMain::SetPopupStyle(GUIPopupStyle style)
{
    PopupStyle = style;
}

void GUIMain::SetPopupAtY(int popup_at_y)
{
    PopupAtMouseY = popup_at_y;
}

void GUIMain::SetPadding(int padding)
{
    Padding = padding;
}

int GUIMain::FindControlAt(int at_x, int at_y, int leeway, bool must_be_clickable) const
{
    // translate to GUI's local coordinates
    Point pt = Space.WorldToLocal(at_x, at_y);
    return FindControlAtLocal(pt.X, pt.Y, leeway, must_be_clickable);
}

int GUIMain::FindControlAtLocal(int at_x, int at_y, int leeway, bool must_be_clickable) const
{
    for (size_t i = Controls.size(); i-- > 0;)
    {
        const int ctrl_index = ControlDrawOrder[i];
        if (!Controls[ctrl_index]->IsVisible())
            continue;
        if (!Controls[ctrl_index]->IsClickable() && must_be_clickable)
            continue;
        if (Controls[ctrl_index]->IsOverControl(at_x, at_y, leeway))
            return ctrl_index;
    }
    return -1;
}

int GUIMain::GetControlUnderMouse() const
{
    if (MouseOverControl >= 0)
        return MouseOverControl;
    else if (MouseOverControl == MOVER_MOUSEDOWNLOCKED)
        return MouseDownControl;
    else
        return -1;
}

int GUIMain::GetControlCount() const
{
    return static_cast<int>(Controls.size());
}

GUIControl *GUIMain::GetControl(int index) const
{
    if (index < 0 || (size_t)index >= Controls.size())
        return nullptr;
    return Controls[index];
}

GUIControlType GUIMain::GetControlType(int index) const
{
    if (index < 0 || (size_t)index >= ControlRefs.size())
        return kGUIControlUndefined;
    return ControlRefs[index].first;
}

int GUIMain::GetControlID(int index) const
{
    if (index < 0 || (size_t)index >= ControlRefs.size())
        return -1;
    return ControlRefs[index].second;
}

const std::vector<int> &GUIMain::GetControlsDrawOrder() const
{
    return ControlDrawOrder;
}

const std::vector<GUIMain::ControlRef> &GUIMain::GetControlRefs() const
{
    return ControlRefs;
}

bool GUIMain::IsInteractableAt(int x, int y) const
{
    if (!IsDisplayed())
        return false;
    if (!IsClickable())
        return false;

    // transform to GUI's local coordinates
    Point pt = Space.WorldToLocal(x, y);
    return ((pt.X >= 0) && (pt.Y >= 0) && (pt.X < Width) && (pt.Y < Height));
}

void GUIMain::OnSpriteUpdate(int sprite_num)
{
    if (BackgroundImage == sprite_num)
        MarkChanged();
}

void GUIMain::MarkControlChanged()
{
    ControlsChanged = true;
}

void GUIMain::NotifyControlPosition()
{
    // Force it to re-check for which control is under the mouse
    MouseWasAt.X = -1;
    MouseWasAt.Y = -1;
    ControlsChanged = true; // for software render, and in case of shape change
}

void GUIMain::NotifyControlState(int ctrl_id, bool mark_changed)
{
    MouseWasAt.X = -1;
    MouseWasAt.Y = -1;
    ControlsChanged |= mark_changed;
    // Update cursor-over-control state, if necessary
    const int over_ctrl = MouseOverControl;
    if (!IsPolling && (ctrl_id >= 0) && (ctrl_id == over_ctrl) && ((size_t)ctrl_id < Controls.size()) &&
        (!Controls[over_ctrl]->IsClickable() || !Controls[over_ctrl]->IsVisible() || !Controls[over_ctrl]->IsEnabled()))
    {
        MouseOverControl = -1;
        Controls[over_ctrl]->OnMouseLeave();
    }
}

void GUIMain::ClearChanged()
{
    Changed = false;
    ControlsChanged = false;
}

void GUIMain::ResetActiveControl()
{
    // If some control had mouse press lock to it, then reset this and notify control
    if (MouseOverControl == MOVER_MOUSEDOWNLOCKED)
        MouseOverControl = MouseDownControl;
    // Leave previous control (if any was focused)
    if (MouseOverControl >= 0)
        Controls[MouseOverControl]->OnMouseLeave();
    // If there was a control which had mouse button pressed on, then unpress it,
    // but do this *after* Leave event, so that it won't activate.
    if (MouseDownControl >= 0)
        Controls[MouseDownControl]->OnMouseUp();

    MouseOverControl = -1;
    MouseDownControl = -1;
}

void GUIMain::ResetOverControl()
{
    ResetActiveControl();

    // Force it to re-check for which control is under the mouse
    MouseWasAt.X = -1;
    MouseWasAt.Y = -1;
    WasFocused = false; // reset the focus state too, for now
}

void GUIMain::AddControl(GUIControlType type, int id, GUIControl *control)
{
    ControlRefs.emplace_back(type, id);
    Controls.push_back(control);
}

void GUIMain::RemoveAllControls()
{
    ControlRefs.clear();
    Controls.clear();
}

bool GUIMain::BringControlToFront(int index)
{
    return SetControlZOrder(index, (int)Controls.size() - 1);
}

void GUIMain::DrawSelf(Bitmap *ds)
{
    set_our_eip(375);

    if ((Width < 1) || (Height < 1))
        return;

    assert(GUI::Context.Spriteset);
    SpriteCache &spriteset = *GUI::Context.Spriteset;

    set_our_eip(376);

    if (BackgroundColor != 0)
        ds->Fill(ds->GetCompatibleColor(BackgroundColor));

    set_our_eip(377);

    color_t draw_color;
    if (ForegroundColor != BackgroundColor)
    {
        draw_color = ds->GetCompatibleColor(ForegroundColor);
        ds->DrawRect(Rect(0, 0, ds->GetWidth() - 1, ds->GetHeight() - 1), draw_color);
    }

    set_our_eip(378);

    if (BackgroundImage > 0 && spriteset.DoesSpriteExist(BackgroundImage))
        draw_gui_sprite(ds, BackgroundImage, 0, 0);

    set_our_eip(379);
}

void GUIMain::DrawWithControls(Bitmap *ds)
{
    ds->ResetClip();
    DrawSelf(ds);
    DrawControls(ds);
}

void GUIMain::DrawControls(Bitmap *ds)
{
    if (GUI::ShouldSkipControls(this))
        return; // don't draw GUI controls

    Bitmap temp_bmp, temp_bmp2, temp_bmp3; // in case we need transforms
    for (size_t ctrl_index = 0; ctrl_index < Controls.size(); ++ctrl_index)
    {
        set_eip_guiobj(ControlDrawOrder[ctrl_index]);

        GUIControl *control = Controls[ControlDrawOrder[ctrl_index]];
        Size control_size = control->GetSize();

        // Note that the control is invisible not only when Visible property is false,
        // but also according to a combination of being disabled and some disabled gui modes
        if (!GUI::IsGUIVisible(control))
            continue;
        // Control's size is empty, no sense in drawing it
        if (control_size.IsNull())
            continue;

        if (GUI::Options.ClipControls && control->IsContentClipped())
            ds->SetClip(control->GetGraphicSpace().AABB());
        else
            ds->ResetClip();

        const int control_x = control->GetX();
        const int control_y = control->GetY();

        // Depending on draw properties - draw directly on the gui surface, or use a buffer
        if (control->GetOpacity() == 255 && control->GetBlendMode() == kBlend_Normal &&
            control->GetScale() == Pointf(1.f, 1.f) && control->GetRotation() == 0.f)
        {
            control->Draw(ds, control_x, control_y);
            // Reset clip, in case control does temporary surface clipping
            ds->ResetClip();
        }
        else
        {
            const Rect rc = control->CalcGraphicRect(GUI::Options.ClipControls && control->IsContentClipped());
            temp_bmp.CreateTransparent(rc.GetWidth(), rc.GetHeight());
            control->Draw(&temp_bmp, -rc.Left, -rc.Top);
            Bitmap *src_bmp = &temp_bmp;
            if (control->GetScale() != Pointf(1.f, 1.f))
            {
                const Rect scaled_rc =
                    RectWH(0, 0, rc.GetWidth() * control->GetScale().X, rc.GetHeight() * control->GetScale().Y);
                temp_bmp2.CreateTransparent(scaled_rc.GetWidth(), scaled_rc.GetHeight());
                temp_bmp2.StretchBlt(src_bmp, RectWH(scaled_rc.GetSize()));
                src_bmp = &temp_bmp2;
            }
            if (control->GetRotation() != 0.f)
            {
                const Size rot_sz = RotateSize(src_bmp->GetSize(), control->GetRotation());
                temp_bmp3.CreateTransparent(rot_sz.Width, rot_sz.Height);
                // (+ width%2 fixes one pixel offset problem)
                temp_bmp3.RotateBlt(src_bmp, rot_sz.Width / 2 + rot_sz.Width % 2, rot_sz.Height / 2,
                                    src_bmp->GetWidth() / 2, src_bmp->GetHeight() / 2,
                                    control->GetRotation()); // clockwise
                src_bmp = &temp_bmp3;
            }
            Point control_at = control->GetGraphicSpace().AABB().GetLT();
            draw_gui_sprite(ds, control_at.X, control_at.Y, src_bmp, control->GetBlendMode(), control->GetOpacity());
        }

        const bool is_highlighted = HighlightControl == ControlDrawOrder[ctrl_index];
        if (is_highlighted)
        {
            color_t draw_color = GUI::GetStandardColorForBitmap(13);
            DrawBlob(ds, control_x + control_size.Width - 1 - 1, control_y, draw_color);
            DrawBlob(ds, control_x, control_y + control_size.Height - 1 - 1, draw_color);
            DrawBlob(ds, control_x, control_y, draw_color);
            DrawBlob(ds, control_x + control_size.Width - 1 - 1, control_y + control_size.Height - 1 - 1, draw_color);
        }
        if (GUI::Options.OutlineControls)
        {
            // draw a dotted outline round all objects
            color_t draw_color = GUI::GetStandardColorForBitmap(is_highlighted ? 13 : 14);
            for (int i = 0; i < control_size.Width; i += 2)
            {
                ds->PutPixel(i + control_x, control_y, draw_color);
                ds->PutPixel(i + control_x, control_y + control_size.Height - 1, draw_color);
            }
            for (int i = 0; i < control_size.Height; i += 2)
            {
                ds->PutPixel(control_x, i + control_y, draw_color);
                ds->PutPixel(control_x + control_size.Width - 1, i + control_y, draw_color);
            }
        }
    }

    set_our_eip(380);
}

void GUIMain::DrawBlob(Bitmap *ds, int x, int y, color_t draw_color)
{
    ds->FillRect(Rect(x, y, x + 1, y + 1), draw_color);
}

void GUIMain::Poll(int mx, int my, bool has_focus)
{
    IsPolling = true;
    // transform to GUI's local coordinates
    Point pt = Space.WorldToLocal(mx, my);
    mx = pt.X;
    my = pt.Y;

    // If GUI just went out of focus then reset focus on any control that had it
    if (!has_focus && WasFocused && (MouseOverControl != MOVER_MOUSEDOWNLOCKED))
    {
        ResetActiveControl();
    }

    // Mouse button is still held, report mouse motion;
    // do this even if no focus (held mouse button and moved cursor outside of GUI?)
    if (MouseOverControl == MOVER_MOUSEDOWNLOCKED)
    {
        Controls[MouseDownControl]->OnMouseMove(mx, my);
    }

    // If GUI has focus, and mouse moved from the last saved pos, then update controls
    // Also update if GUI did not have a focus, but now has
    if (has_focus && ((mx != MouseWasAt.X || my != MouseWasAt.Y) || (WasFocused != has_focus)))
    {
        int ctrl_index = FindControlAtLocal(mx, my, 0, true);

        if (MouseOverControl == MOVER_MOUSEDOWNLOCKED)
        {
            // do nothing here
        }
        else if (ctrl_index != MouseOverControl)
        {
            // A different control is focused, or none at all
            // Leave previous control (if any was focused)
            if (MouseOverControl >= 0)
                Controls[MouseOverControl]->OnMouseLeave();

            if ((ctrl_index >= 0) && GUI::IsGUIEnabled(Controls[ctrl_index]) && Controls[ctrl_index]->IsClickable())
            {
                // Focus and Enter another, enabled and clickable control
                MouseOverControl = ctrl_index;
                if (MouseOverControl >= 0)
                {
                    Controls[MouseOverControl]->OnMouseEnter();
                    Controls[MouseOverControl]->OnMouseMove(mx, my);
                }
            }
            else
            {
                // No active control beyond the cursor - reset focus
                MouseOverControl = -1;
            }
        }
        else if (MouseOverControl >= 0)
        {
            // Same active control is focused, report mouse motion
            Controls[MouseOverControl]->OnMouseMove(mx, my);
        }
    }

    WasFocused = has_focus;
    MouseWasAt = Point(mx, my);
    IsPolling = false;
}

HError GUIMain::RebuildArray(GUIRefCollection &gui_objs)
{
    GUIControlType ctrl_type;
    int array_index;

    Controls.resize(ControlRefs.size());
    for (size_t i = 0; i < Controls.size(); ++i)
    {
        ctrl_type = ControlRefs[i].first;
        array_index = ControlRefs[i].second;

        if (array_index < 0)
            return new Error("GUIMain (%d): invalid control ID %d in ref #%zu", ID, array_index, i);

        if (ctrl_type == kGUIButton)
            Controls[i] = &gui_objs.Buttons[array_index];
        else if (ctrl_type == kGUILabel)
            Controls[i] = &gui_objs.Labels[array_index];
        else if (ctrl_type == kGUIInvWindow)
            Controls[i] = &gui_objs.InvWindows[array_index];
        else if (ctrl_type == kGUISlider)
            Controls[i] = &gui_objs.Sliders[array_index];
        else if (ctrl_type == kGUITextBox)
            Controls[i] = &gui_objs.TextBoxes[array_index];
        else if (ctrl_type == kGUIListBox)
            Controls[i] = &gui_objs.ListBoxes[array_index];
        else
            return new Error("GUIMain (%d): unknown control type %d in ref #%zu", ID, ctrl_type, i);

        Controls[i]->SetParentID(ID);
        Controls[i]->SetID(i);
    }

    ResortZOrder();
    return HError::None();
}

// Tells if the first control is drawn below the second one
bool GUIControlZOrder(const GUIControl *e1, const GUIControl *e2)
{
    return e1->GetZOrder() < e2->GetZOrder();
}

void GUIMain::ResortZOrder()
{
    std::vector<GUIControl *> ctrl_sort = Controls;
    std::sort(ctrl_sort.begin(), ctrl_sort.end(), GUIControlZOrder);

    ControlDrawOrder.resize(ctrl_sort.size());
    for (size_t i = 0; i < ctrl_sort.size(); ++i)
        ControlDrawOrder[i] = ctrl_sort[i]->GetID();
}

void GUIMain::SetClickable(bool on)
{
    if (on != ((Flags & kGUIMain_Clickable) != 0))
    {
        Flags = (Flags & ~kGUIMain_Clickable) | kGUIMain_Clickable * on;
        ResetOverControl(); // clear the cursor-over-control
    }
}

void GUIMain::SetConceal(bool on)
{
    if (on != ((Flags & kGUIMain_Concealed) != 0))
    {
        Flags = (Flags & ~kGUIMain_Concealed) | kGUIMain_Concealed * on;
        ResetOverControl(); // clear the cursor-over-control
    }
}

bool GUIMain::SendControlToBack(int index)
{
    return SetControlZOrder(index, 0);
}

bool GUIMain::SetControlZOrder(int index, int z_order)
{
    if (index < 0 || (size_t)index >= Controls.size())
        return false; // no such control

    z_order = Math::Clamp(z_order, 0, (int)Controls.size() - 1);
    const int old_z_order = Controls[index]->GetZOrder();
    if (old_z_order == z_order)
        return false; // no change

    const bool move_back = z_order < old_z_order; // back is at zero index
    const int left = move_back ? z_order : old_z_order;
    const int right = move_back ? old_z_order : z_order;
    for (size_t i = 0; i < Controls.size(); ++i)
    {
        const int i_z_order = Controls[i]->GetZOrder();
        if (i_z_order == old_z_order)
        {
            Controls[i]->SetZOrder(z_order); // the control we are moving
        }
        else if (i_z_order >= left && i_z_order <= right)
        {
            // controls in between old and new positions shift towards free place
            if (move_back)
                Controls[i]->SetZOrder(i_z_order + 1); // move to front
            else
                Controls[i]->SetZOrder(i_z_order - 1); // move to back
        }
    }
    ResortZOrder();
    NotifyControlPosition();
    return true;
}

void GUIMain::SetTextWindow(bool on)
{
    Flags = (Flags & ~kGUIMain_TextWindow) | kGUIMain_TextWindow * on;
}

void GUIMain::SetVisible(bool on)
{
    if (on != ((Flags & kGUIMain_Visible) != 0))
    {
        Flags = (Flags & ~kGUIMain_Visible) | kGUIMain_Visible * on;
        ResetOverControl(); // clear the cursor-over-control
    }
}

void GUIMain::SetHighlightControl(int control_index)
{
    HighlightControl = control_index;
}

void GUIMain::OnMouseButtonDown(int mx, int my)
{
    if (MouseOverControl < 0)
        return;

    // don't activate disabled buttons
    if (!GUI::IsGUIEnabled(Controls[MouseOverControl]) || !Controls[MouseOverControl]->IsVisible() ||
        !Controls[MouseOverControl]->IsClickable())
        return;

    // transform to GUI's local coordinates
    Point pt = Space.WorldToLocal(mx, my);

    MouseDownControl = MouseOverControl;
    if (Controls[MouseOverControl]->OnMouseDown())
        MouseOverControl = MOVER_MOUSEDOWNLOCKED;
    Controls[MouseDownControl]->OnMouseMove(pt.X, pt.Y);
}

void GUIMain::OnMouseButtonUp()
{
    // MouseOverControl was locked by the pressed control - reset it back to normal, but on the
    // control that was pressed, so that an OnMouseLeave gets fired if necessary
    if (MouseOverControl == MOVER_MOUSEDOWNLOCKED)
    {
        MouseOverControl = MouseDownControl;
        MouseWasAt.X = -1; // force update
    }

    if (MouseDownControl < 0)
        return;

    Controls[MouseDownControl]->OnMouseUp();
    MouseDownControl = -1;
}

// Game data layout of one GUI: name, OnClick handler name, x, y, width, height, control count,
// popup style, popup-at-mouse-Y, background color, background image, foreground color, flags,
// opacity, z-order, id, padding (all int32), then one packed int32 per control ref:
// control type in the high 16 bits, index in the global array of that type in the low 16 bits.
void GUIMain::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    ScriptName = StrUtil::ReadString(in);
    Events.SetHandler(kGUIEvent_OnClick, StrUtil::ReadString(in)); // old-style event table
    X = in->ReadInt32();
    Y = in->ReadInt32();
    Width = in->ReadInt32();
    Height = in->ReadInt32();
    const size_t ctrl_count = in->ReadInt32();
    PopupStyle = (GUIPopupStyle)in->ReadInt32();
    PopupAtMouseY = in->ReadInt32();
    BackgroundColor = in->ReadInt32();
    BackgroundImage = in->ReadInt32();
    ForegroundColor = in->ReadInt32();
    Flags = in->ReadInt32();
    Opacity = in->ReadInt32();
    ZOrder = in->ReadInt32();
    ID = in->ReadInt32();
    Padding = in->ReadInt32();

    if (ctrl_count > 0)
    {
        ControlRefs.resize(ctrl_count);
        for (uint32_t i = 0; i < ctrl_count; ++i)
        {
            const uint32_t ref_packed = in->ReadInt32();
            ControlRefs[i].first = (GUIControlType)((ref_packed >> 16) & 0xFFFF);
            ControlRefs[i].second = ref_packed & 0xFFFF;
        }
    }

    MarkChanged();
    UpdateGraphicSpace();
}

void GUIMain::ReadFromSavegame(Common::Stream *in, GuiSvgVersion svg_ver, std::vector<ControlRef> &ctrl_refs)
{
    // Properties
    Flags = in->ReadInt32();
    X = in->ReadInt32();
    Y = in->ReadInt32();
    Width = in->ReadInt32();
    Height = in->ReadInt32();
    BackgroundImage = in->ReadInt32();
    Opacity = in->ReadInt32();
    if (svg_ver < kGuiSvgVersion_40034)
        Opacity = GfxDef::LegacyTrans255ToAlpha255(Opacity);
    ZOrder = in->ReadInt32();

    BackgroundColor = in->ReadInt32();
    ForegroundColor = in->ReadInt32();
    Padding = in->ReadInt32();
    PopupAtMouseY = in->ReadInt32();

    // Dynamic values
    in->ReadInt32(); // the focused control, which nothing used (always -1)
    HighlightControl = in->ReadInt32();
    MouseOverControl = in->ReadInt32();
    MouseDownControl = in->ReadInt32();
    MouseWasAt.X = in->ReadInt32();
    MouseWasAt.Y = in->ReadInt32();

    // Control refs
    if (svg_ver >= kGuiSvgVersion_40010)
    {
        uint32_t ctrl_count = in->ReadInt32();
        ctrl_refs.resize(ctrl_count);
        for (uint32_t i = 0; i < ctrl_count; ++i)
        {
            const uint32_t ref_packed = in->ReadInt32();
            ctrl_refs[i].first = (GUIControlType)((ref_packed >> 16) & 0xFFFF);
            ctrl_refs[i].second = ref_packed & 0xFFFF;
        }
    }

    if (svg_ver >= kGuiSvgVersion_40026)
    {
        PopupStyle = static_cast<GUIPopupStyle>(in->ReadInt32());
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
    }

    BlendMode = (Common::BlendMode)in->ReadInt32();

    // Reserved for colour options
    in->ReadInt32(); // colour flags
    in->ReadInt32(); // tint rgb + s
    in->ReadInt32(); // tint light (or light level)
    // Reserved for transform options
    in->ReadInt32();              // sprite transform flags1
    in->ReadInt32();              // sprite transform flags2
    Scale.X = in->ReadFloat32();  // transform scale x
    Scale.Y = in->ReadFloat32();  // transform scale y
    in->ReadInt32();              // transform skew x
    in->ReadInt32();              // transform skew y
    Rotation = in->ReadFloat32(); // transform rotate
    in->ReadInt32();              // sprite pivot x
    in->ReadInt32();              // sprite pivot y
    in->ReadInt32();              // sprite anchor x
    in->ReadInt32();              // sprite anchor y

    // Some of the fields above were not valid in previous versions,
    // and value 0 cannot be default either.
    if (svg_ver <= kGuiSvgVersion_400)
    {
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

    MarkChanged();
    UpdateGraphicSpace();
}

// Skips one GUI's data in a save, mirroring ReadFromSavegame; the control refs are read
// into ctrl_refs. The layout, as int32 values: 18 properties and dynamic values, the control
// count and refs, 4 values since kGuiSvgVersion_40026, 15 values (blend mode, reserved
// colour and transform options), 4 values since kGuiSvgVersion_40018 (shader).
void GUIMain::SkipSavestate(Stream *in, GuiSvgVersion svg_ver, std::vector<ControlRef> *ctrl_refs)
{
    in->Seek(18 * sizeof(int32_t));

    // FIXME: ReadFromSavegame reads control refs since kGuiSvgVersion_40010 only, so a save of 4000000
    // to 4000009 (which has none) is misread here
    // FIXME: with ctrl_refs == nullptr only the control refs are skipped, and the values after
    // them are not; the only caller (PrescanGUI) always passes ctrl_refs
    if (!ctrl_refs)
    {
        in->Seek(in->ReadInt32() * sizeof(int32_t));
        return;
    }

    uint32_t ctrl_count = in->ReadInt32();
    ctrl_refs->resize(ctrl_count);
    for (uint32_t i = 0; i < ctrl_count; ++i)
    {
        const uint32_t ref_packed = in->ReadInt32();
        (*ctrl_refs)[i].first = (GUIControlType)((ref_packed >> 16) & 0xFFFF);
        (*ctrl_refs)[i].second = ref_packed & 0xFFFF;
    }

    if (svg_ver >= kGuiSvgVersion_40026)
    {
        in->Seek(4 * sizeof(int32_t));
    }

    in->Seek(15 * sizeof(int32_t));
    if (svg_ver >= kGuiSvgVersion_40018)
    {
        in->Seek(4 * sizeof(int32_t));
    }
}

void GUIMain::WriteToSavegame(Common::Stream *out) const
{
    // Properties
    out->WriteInt32(Flags);
    out->WriteInt32(X);
    out->WriteInt32(Y);
    out->WriteInt32(Width);
    out->WriteInt32(Height);
    out->WriteInt32(BackgroundImage);
    out->WriteInt32(Opacity);
    out->WriteInt32(ZOrder);
    out->WriteInt32(BackgroundColor);
    out->WriteInt32(ForegroundColor);
    out->WriteInt32(Padding);
    out->WriteInt32(PopupAtMouseY);
    // Dynamic values
    out->WriteInt32(-1); // the focused control, which nothing used
    out->WriteInt32(HighlightControl);
    out->WriteInt32(MouseOverControl);
    out->WriteInt32(MouseDownControl);
    out->WriteInt32(MouseWasAt.X);
    out->WriteInt32(MouseWasAt.Y);
    // Control refs (for asserting controls data on restoration,
    // and also in case if we support dynamic creation of controls)
    out->WriteInt32(static_cast<uint32_t>(ControlRefs.size()));
    for (const auto &ref : ControlRefs)
    {
        uint32_t ref_packed = ((ref.first & 0xFFFF) << 16) | (ref.second & 0xFFFF);
        out->WriteInt32(ref_packed);
    }
    // kGuiSvgVersion_40026
    out->WriteInt32(PopupStyle);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);
    // since kGuiSvgVersion_400
    out->WriteInt32(BlendMode);
    // Reserved for colour options
    out->WriteInt32(0); // colour flags
    out->WriteInt32(0); // tint rgb + s
    out->WriteInt32(0); // tint light (or light level)
    // Reserved for transform options
    out->WriteInt32(0);          // sprite transform flags1
    out->WriteInt32(0);          // sprite transform flags2
    out->WriteFloat32(Scale.X);  // transform scale x
    out->WriteFloat32(Scale.Y);  // transform scale y
    out->WriteInt32(0);          // transform skew x
    out->WriteInt32(0);          // transform skew y
    out->WriteFloat32(Rotation); // transform rotate
    out->WriteInt32(0);          // sprite pivot x
    out->WriteInt32(0);          // sprite pivot y
    out->WriteInt32(0);          // sprite anchor x
    out->WriteInt32(0);          // sprite anchor y
    // kGuiSvgVersion_40018
    out->WriteInt32(ShaderID);
    out->WriteInt32(ShaderHandle);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
}


const int GuiContext::StandardColors[MaxStandardColors] = {
    0x000000, 0x0000A0, 0x00A000, 0x00A0A0, 0xA00000, 0xA000A0, 0xA05000, 0xA0A0A0, // 0  - 7
    0x505050, 0x5050FF, 0x50FF50, 0x50FFFF, 0xFF5050, 0xFF50FF, 0xFFFF50, 0xFFFFFF, // 8  - 15
    0x000000, 0x101010, 0x202020, 0x303030, 0x404040, 0x505050, 0x606060, 0x707070, // 16 - 23
    0x808080, 0x909090, 0xA0A0A0, 0xB0B0B0, 0xC0C0C0, 0xD0D0D0, 0xE0E0E0, 0xF0F0F0  // 24 - 31
};


namespace GUI
{

GameDataVersion DataVersion = kGameVersion_Undefined;
GuiVersion GameGuiVersion = kGuiVersion_Undefined;

int GetStandardColor(int index)
{
    assert(Context.GameColorDepth > 0);
    assert(index >= 0 && index < GuiContext::MaxStandardColors);
    if (index < 0 || index >= GuiContext::MaxStandardColors)
        index = 0;
    if (Context.GameColorDepth == 8)
        return index;
    return GuiContext::StandardColors[index] | (0xFF << 24);
}

int GetStandardColorForBitmap(int index)
{
    assert(Context.GameColorDepth > 0);
    return BitmapHelper::AGSColorToBitmapColor(GetStandardColor(index), Context.GameColorDepth);
}

int CalcFontGraphicalHExtent(int font)
{
    const auto hextent = get_font_surface_hextent(font);
    return hextent.first >= 0 ? 0 : hextent.first;
}

Line CalcFontGraphicalVExtent(int font)
{
    // Following factors are affecting the graphical vertical metrics:
    // * font's real graphical extent (top and bottom offsets relative to the "pen")
    // * custom vertical offset set by user (if non-zero),
    const auto finfo = get_fontinfo(font);
    const auto fextent = get_font_surface_vextent(font);
    int top = fextent.first + std::min(0, finfo.OffsetY);     // apply YOffset only if negative
    int bottom = fextent.second + std::max(0, finfo.OffsetY); // apply YOffset only if positive
    return Line(0, top, 0, bottom);
}

Rect CalcTextPosition(const String &text, int font, const Rect &frame, FrameAlignment align, Rect *gr_rect)
{
    const int use_height = get_font_height_outlined(font);
    Rect rc = AlignInRect(frame, RectWH(0, 0, get_text_width_outlined(text.GetCStr(), font), use_height), align);
    if (gr_rect)
    {
        int h_ext = CalcFontGraphicalHExtent(font);
        Line vextent = CalcFontGraphicalVExtent(font);
        *gr_rect =
            RectWH(rc.Left + h_ext, rc.Top + vextent.Y1, rc.GetWidth() + (-h_ext) * 2, vextent.Y2 - vextent.Y1 + 1);
    }
    return rc;
}

Line CalcTextPositionHor(const String &text, int font, int x1, int x2, int y, FrameAlignment align)
{
    int w = get_text_width_outlined(text.GetCStr(), font);
    int x = AlignInHRange(x1, x2, 0, w, align);
    return Line(x, y, x + w - 1, y);
}

Rect CalcTextGraphicalRect(const String &text, int font, const Point &at)
{
    // Calc only width, and let CalcFontGraphicalVExtent() calc height
    int w = get_text_width_outlined(text.GetCStr(), font);
    int h_ext = CalcFontGraphicalHExtent(font);
    Line vextent = CalcFontGraphicalVExtent(font);
    return RectWH(at.X + h_ext, at.Y + vextent.Y1, w + (-h_ext) * 2, vextent.Y2 - vextent.Y1 + 1);
}

Rect CalcTextGraphicalRect(const String &text, int font, const Rect &frame, FrameAlignment align)
{
    Rect gr_rect;
    CalcTextPosition(text, font, frame, align, &gr_rect);
    return gr_rect;
}

Rect CalcTextGraphicalRect(const std::vector<String> &text, size_t item_count, int font, int line_spacing,
                           const Rect &frame, FrameAlignment align, bool limit_by_frame)
{
    item_count = std::min(item_count, text.size()); // safety check
    if (item_count <= 0)
        return {};

    int at_y = 0;
    size_t line_idx = 0u;
    if (limit_by_frame && at_y < frame.Top)
    {
        int skip_lines = (frame.Top - at_y) / line_spacing + 1;
        at_y += line_spacing * skip_lines;
        line_idx += skip_lines;
    }

    Line max_line;
    for (; line_idx < item_count && (!limit_by_frame || at_y <= frame.Bottom); ++line_idx, at_y += line_spacing)
    {
        Line lpos = GUI::CalcTextPositionHor(text[line_idx], font, frame.Left, frame.Right, at_y, align);
        max_line.X2 = std::max(max_line.X2, lpos.X2);
    }
    // Include font fixes for the first and last text line,
    // in case graphical height is different, and there's a VerticalOffset
    int h_ext = CalcFontGraphicalHExtent(font);
    Line vextent = GUI::CalcFontGraphicalVExtent(font);
    Rect text_rc = RectWH(h_ext, vextent.Y1, max_line.X2 - max_line.X1 + 1 + (-h_ext) * 2,
                          at_y - line_spacing + (vextent.Y2 - vextent.Y1 + 1));
    return text_rc;
}

void DrawDisabledEffect(Bitmap *ds, const Rect &rc)
{
    color_t draw_color = GUI::GetStandardColorForBitmap(8);
    for (int at_x = rc.Left; at_x <= rc.Right; ++at_x)
    {
        for (int at_y = rc.Top + at_x % 2; at_y <= rc.Bottom; at_y += 2)
        {
            ds->PutPixel(at_x, at_y, draw_color);
        }
    }
}

void DrawTextAligned(Bitmap *ds, const String &text, int font, color_t text_color, color_t outline_color,
                     const Rect &frame, FrameAlignment align)
{
    Rect pos = CalcTextPosition(text, font, frame, align);
    wouttext_outline(ds, pos.Left, pos.Top, font, text_color, outline_color, kBlend_Normal, text.GetCStr());
}

void DrawTextAlignedHor(Bitmap *ds, const String &text, int font, color_t text_color, color_t outline_color, int x1,
                        int x2, int y, FrameAlignment align)
{
    Line line = CalcTextPositionHor(text, font, x1, x2, y, align);
    wouttext_outline(ds, line.X1, y, font, text_color, outline_color, kBlend_Normal, text.GetCStr());
}

void DrawTextAlignedHor(Bitmap *ds, const String &text, int font, color_t text_color, color_t outline_color,
                        BlendMode blend_mode, int x1, int x2, int y, FrameAlignment align)
{
    Line line = CalcTextPositionHor(text, font, x1, x2, y, align);
    wouttext_outline(ds, line.X1, y, font, text_color, outline_color, blend_mode, text.GetCStr());
}

void DrawTextLinesAligned(Bitmap *ds, const std::vector<String> &text, size_t item_count, int font, int line_spacing,
                          color_t text_color, color_t outline_color, const Rect &frame, FrameAlignment align,
                          bool limit_by_frame)
{
    item_count = std::min(item_count, text.size()); // safety check
    if (item_count <= 0)
        return;

    int total_height = (item_count - 1) * line_spacing + get_font_height(font);
    int at_y = AlignInVRange(frame.Top, frame.Bottom, 0, total_height, align);
    size_t line_idx = 0u;

    if (limit_by_frame && at_y < frame.Top)
    {
        int skip_lines = (frame.Top - at_y) / line_spacing + 1;
        at_y += line_spacing * skip_lines;
        line_idx += skip_lines;
    }

    for (; (line_idx < item_count) && (!limit_by_frame || at_y < frame.Bottom); ++line_idx, at_y += line_spacing)
    {
        GUI::DrawTextAlignedHor(ds, text[line_idx], font, text_color, outline_color, frame.Left, frame.Right, at_y,
                                align);
    }
}

GUILabelMacro FindLabelMacros(const String &text)
{
    int macro_flags = 0;
    std::function<bool(const String &)> fn_scan = [&macro_flags](const String &macro) -> bool
    {
        if (macro.CompareNoCase("gamename") == 0)
            macro_flags |= kLabelMacro_Gamename;
        else if (macro.CompareNoCase("overhotspot") == 0)
            macro_flags |= kLabelMacro_Overhotspot;
        else
            return false;
        return true;
    };
    ScanMacroTokens(text, fn_scan);
    return (GUILabelMacro)macro_flags;
}

String ResolveMacroTokens(const String &text)
{
    std::function<bool(const String &, String &)> fn_resolve = [](const String &macro, String &result) -> bool
    {
        if (macro.CompareNoCase("gamename") == 0)
            result = GUI::Context.GameTitle;
        else if (macro.CompareNoCase("overhotspot") == 0)
            result = GUI::Context.Overhotspot;
        else
            return false;
        return true;
    };
    return AGS::Common::ResolveMacroTokens(text, fn_resolve);
}

// Connects every GUI to its child controls in gui_objs, numbers the controls within
// their GUIs, sorts them by z-order and recalculates the graphic space of GUIs and controls
HError RebuildGUI(std::vector<GUIMain> &guis, GUIRefCollection &gui_objs)
{
    // set up the reverse-lookup array
    for (auto &gui : guis)
    {
        HError err = gui.RebuildArray(gui_objs);
        if (!err)
            return err;
        for (int ctrl_index = 0; ctrl_index < gui.GetControlCount(); ++ctrl_index)
        {
            GUIControl *gui_ctrl = gui.GetControl(ctrl_index);
            gui_ctrl->SetParentID(gui.GetID());
            gui_ctrl->SetID(ctrl_index);
            // The graphic space depends on sprite sizes, which may not be loaded yet
            // when the controls are read from the game data
            gui_ctrl->UpdateGraphicSpace();
        }
        gui.ResortZOrder();
        gui.UpdateGraphicSpace();
    }
    return HError::None();
}

// Game data layout: GUIMAGIC, GUI format version, GUI count, the GUIs; then the count and
// the array of each control type in this order: buttons, labels, inventory windows, sliders,
// text boxes, list boxes
HError ReadGUI(std::vector<GUIMain> &guis, const GameDataVersion data_ver, GuiVersion &gui_version,
               GUIRefCollection &gui_objs, Stream *in)
{
    if (in->ReadInt32() != (int)GUIMAGIC)
        return new Error("ReadGUI: unknown format or file is corrupt");

    // Game data version is used during gui control reading / upgrading
    // TODO: it's possible that all the upgrade code which relies on DataVersion
    // may be moved into UpgradeGUI; in that case we may init DataVersion there.
    DataVersion = data_ver;
    GameGuiVersion = (GuiVersion)in->ReadInt32();
    Debug::Printf(kDbgMsg_Info, "Game GUI version: %d", GameGuiVersion);
    if (GameGuiVersion < kGuiVersion_LowSupported || GameGuiVersion > kGuiVersion_Current)
    {
        return new Error("ReadGUI: format version not supported (required %d, supported %d - %d)", GameGuiVersion,
                         kGuiVersion_LowSupported, kGuiVersion_Current);
    }

    size_t gui_count = in->ReadInt32();
    guis.resize(gui_count);
    gui_version = GameGuiVersion;

    // import the main GUI elements
    for (size_t i = 0; i < gui_count; ++i)
    {
        GUIMain &gui = guis[i];
        gui.ReadFromFile(in, GameGuiVersion);

        // perform fixups
        if (gui.GetHeight() < 2)
            gui.SetSize(gui.GetWidth(), 2);

        // PopupMouseY GUIs should be initially concealed
        if (gui.GetPopupStyle() == kGUIPopupMouseY)
            gui.SetConceal(true);
        // Assign ID to order in array
        gui.SetID(i);
    }

    // buttons
    size_t button_count = static_cast<uint32_t>(in->ReadInt32());
    auto &buttons = gui_objs.Buttons;
    buttons.resize(button_count);
    for (size_t i = 0; i < button_count; ++i)
    {
        buttons[i].ReadFromFile(in, GameGuiVersion);
    }
    // labels
    size_t label_count = static_cast<uint32_t>(in->ReadInt32());
    auto &labels = gui_objs.Labels;
    labels.resize(label_count);
    for (size_t i = 0; i < label_count; ++i)
    {
        labels[i].ReadFromFile(in, GameGuiVersion);
    }
    // inv controls
    size_t inv_window_count = static_cast<uint32_t>(in->ReadInt32());
    auto &inv_windows = gui_objs.InvWindows;
    inv_windows.resize(inv_window_count);
    for (size_t i = 0; i < inv_window_count; ++i)
    {
        inv_windows[i].ReadFromFile(in, GameGuiVersion);
    }
    // sliders
    size_t slider_count = static_cast<uint32_t>(in->ReadInt32());
    auto &sliders = gui_objs.Sliders;
    sliders.resize(slider_count);
    for (size_t i = 0; i < slider_count; ++i)
    {
        sliders[i].ReadFromFile(in, GameGuiVersion);
    }
    // text boxes
    size_t text_box_count = static_cast<uint32_t>(in->ReadInt32());
    auto &text_boxes = gui_objs.TextBoxes;
    text_boxes.resize(text_box_count);
    for (size_t i = 0; i < text_box_count; ++i)
    {
        text_boxes[i].ReadFromFile(in, GameGuiVersion);
    }
    // list boxes
    size_t list_box_count = static_cast<uint32_t>(in->ReadInt32());
    auto &list_boxes = gui_objs.ListBoxes;
    list_boxes.resize(list_box_count);
    for (size_t i = 0; i < list_box_count; ++i)
    {
        list_boxes[i].ReadFromFile(in, GameGuiVersion);
    }

    return HError::None();
}

void SetExcludedFromDisabled(GUIControl *control, bool on)
{
    if (on)
    {
        Context.GuiControlExcludedFromDisabled = control->GetID();
        Context.GuiExcludedFromDisabled = control->GetParentID();
    }
    else
    {
        Context.GuiControlExcludedFromDisabled = -1;
        Context.GuiExcludedFromDisabled = -1;
    }

    if (Context.DisabledState != kGuiDis_Undefined && Context.DisabledState != kGuiDis_Unchanged)
        control->MarkChanged();
}

} // namespace GUI

} // namespace Common
} // namespace AGS
