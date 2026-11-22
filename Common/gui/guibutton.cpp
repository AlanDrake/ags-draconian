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
#include "gui/guibutton.h"

#include "font/fonts.h"
#include "game/game_struct_defines.h"
#include "game/view_def.h"
#include "gfx/sprite_cache.h"
#include "gui/guimain.h" // TODO: extract helper functions
#include "util/field_table.h"
#include "util/stream.h"
#include "util/string_utils.h"

namespace AGS
{
namespace Common
{

namespace
{

// ClickAction, ClickData: what a click does, which the game file gives and the script cannot change
constexpr FieldRow<GUIButtonDef> kGUIButtonDefFields[] = {
    Field<&GUIButtonDef::ButtonFlags>("ButtonFlags"),
    Field<&GUIButtonDef::BorderShadeColor>("BorderShadeColor"),
    Field<&GUIButtonDef::MouseOverBackColor>("MouseOverBackColor"),
    Field<&GUIButtonDef::PushedBackColor>("PushedBackColor"),
    Field<&GUIButtonDef::MouseOverBorderColor>("MouseOverBorderColor"),
    Field<&GUIButtonDef::PushedBorderColor>("PushedBorderColor"),
    Field<&GUIButtonDef::MouseOverTextColor>("MouseOverTextColor"),
    Field<&GUIButtonDef::PushedTextColor>("PushedTextColor"),
    Field<&GUIButtonDef::NormalImage>("NormalImage"),
    Field<&GUIButtonDef::MouseOverImage>("MouseOverImage"),
    Field<&GUIButtonDef::PushedImage>("PushedImage"),
    Field<&GUIButtonDef::ClickAction>("ClickAction", FieldRole::FromDefinition),
    Field<&GUIButtonDef::ClickData>("ClickData", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kGUIButtonDefFields), "GUIButtonDef: a field has no row in kGUIButtonDefFields");

// The Current* fields, the placeholder and IsUnnamed are computed from the button's state, images and text
// (UpdateCurrentImage, OnTextChanged)
constexpr FieldRow<GUIButtonState> kGUIButtonStateFields[] = {
    Field<&GUIButtonState::ImageFlags>("ImageFlags"),
    Field<&GUIButtonState::ImageOffsetX>("ImageOffsetX"),
    Field<&GUIButtonState::ImageOffsetY>("ImageOffsetY"),
    Field<&GUIButtonState::Pushed>("Pushed", FieldRole::Transient),
    Field<&GUIButtonState::MouseOver>("MouseOver", FieldRole::Transient),
    Field<&GUIButtonState::CurrentImage>("CurrentImage", FieldRole::Derived),
    Field<&GUIButtonState::CurrentImageFlags>("CurrentImageFlags", FieldRole::Derived),
    Field<&GUIButtonState::CurrentImageOffsetX>("CurrentImageOffsetX", FieldRole::Derived),
    Field<&GUIButtonState::CurrentImageOffsetY>("CurrentImageOffsetY", FieldRole::Derived),
    Field<&GUIButtonState::CurrentBackColor>("CurrentBackColor", FieldRole::Derived),
    Field<&GUIButtonState::CurrentBorderColor>("CurrentBorderColor", FieldRole::Derived),
    Field<&GUIButtonState::CurrentTextColor>("CurrentTextColor", FieldRole::Derived),
    Field<&GUIButtonState::Placeholder>("Placeholder", FieldRole::Derived),
    Field<&GUIButtonState::IsUnnamed>("IsUnnamed", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kGUIButtonStateFields), "GUIButtonState: a field has no row in kGUIButtonStateFields");

} // namespace

FieldTable<GUIButtonDef> GUIButtonDef::Fields()
{
    return {"GUIButtonDef", kGUIButtonDefFields};
}

FieldTable<GUIButtonState> GUIButtonState::Fields()
{
    return {"GUIButtonState", kGUIButtonStateFields};
}

/* static */ ScriptEventSchema GUIButton::_eventSchema = {{
    {"OnClick", kButtonEvent_OnClick},
    {"OnFrameEvent", kButtonEvent_OnFrameEvent},
}};

GUIButton::GUIButton() : GUITextFieldControl(&GUIButton::_eventSchema)
{
    TextAlignment = kAlignTopCenter;
    PaddingX = DefaultHorPadding;
    PaddingY = DefaultVerPadding;
    BackgroundColor = 7;
    BorderColor = 15;
    Flags |= kGUICtrl_ShowBorder | kGUICtrl_SolidBack;
    UpdateControlRect();
}

void GUIButton::SetDynamicColors(bool on)
{
    ButtonFlags = (ButtonFlags & ~kButton_DynamicColors) | kButton_DynamicColors * on;
    UpdateCurrentImage();
}

void GUIButton::SetFlatStyle(bool on)
{
    ButtonFlags = (ButtonFlags & ~kButton_FlatStyle) | kButton_FlatStyle * on;
    UpdateCurrentImage();
}

void GUIButton::SetMouseOverBackColor(int color)
{
    MouseOverBackColor = color;
    UpdateCurrentImage();
}

void GUIButton::SetPushedBackColor(int color)
{
    PushedBackColor = color;
    UpdateCurrentImage();
}

void GUIButton::SetMouseOverBorderColor(int color)
{
    MouseOverBorderColor = color;
    UpdateCurrentImage();
}

void GUIButton::SetPushedBorderColor(int color)
{
    PushedBorderColor = color;
    UpdateCurrentImage();
}

void GUIButton::SetBorderShadeColor(int color)
{
    BorderShadeColor = color;
    MarkChanged();
}

void GUIButton::SetMouseOverTextColor(int color)
{
    MouseOverTextColor = color;
    UpdateCurrentImage();
}

void GUIButton::SetPushedTextColor(int color)
{
    PushedTextColor = color;
    UpdateCurrentImage();
}

int GUIButton::GetCurrentImage() const
{
    return CurrentImage;
}

int GUIButton::GetNormalImage() const
{
    return NormalImage;
}

int GUIButton::GetMouseOverImage() const
{
    return MouseOverImage;
}

int GUIButton::GetPushedImage() const
{
    return PushedImage;
}

GraphicFlip GUIButton::GetImageFlip() const
{
    return GfxDef::GetFlipFromFlags(ImageFlags);
}

GUIButtonPlaceholder GUIButton::GetPlaceholder() const
{
    return Placeholder;
}

bool GUIButton::IsImageButton() const
{
    return NormalImage > 0;
}

bool GUIButton::IsClippingImage() const
{
    return (Flags & kGUICtrl_Clip) != 0;
}

bool GUIButton::HasAction() const
{
    return ClickAction[kGUIClickLeft] != kGUIAction_None || ClickAction[kGUIClickRight] != kGUIAction_None;
}

GUIClickAction GUIButton::GetClickAction(GUIClickMouseButton button) const
{
    if (button < kGUIClickLeft || button >= kNumGUIClicks)
        return kGUIAction_None;

    return ClickAction[button];
}

int GUIButton::GetClickData(GUIClickMouseButton button) const
{
    if (button < kGUIClickLeft || button >= kNumGUIClicks)
        return kGUIAction_None;

    return ClickData[button];
}

void GUIButton::SetClickAction(GUIClickMouseButton button, GUIClickAction action, int data)
{
    if (button < kGUIClickLeft || button >= kNumGUIClicks)
        return;

    ClickAction[button] = action;
    ClickData[button] = data;
}

Rect GUIButton::CalcGraphicRect(bool clipped)
{
    if (clipped)
        return RectWH(0, 0, Width, Height);

    assert(GUI::Context.Spriteset);
    SpriteCache &spriteset = *GUI::Context.Spriteset;

    // TODO: need to find a way to cache image and text position, or there'll be some repetition
    Rect rc = RectWH(0, 0, Width, Height);
    if (IsImageButton())
    {
        if (IsClippingImage())
            return rc;
        // Main button graphic
        if (spriteset.DoesSpriteExist(CurrentImage))
            rc = SumRects(
                rc, RectWH(0, 0, get_adjusted_spritewidth(CurrentImage), get_adjusted_spriteheight(CurrentImage)));
        // Optionally merge with the inventory pic
        const int gui_inv_pic = GUI::Context.InventoryPic;
        if (Placeholder != kButtonPlace_None && gui_inv_pic >= 0)
        {
            Size inv_sz = Size(get_adjusted_spritewidth(gui_inv_pic), get_adjusted_spriteheight(gui_inv_pic));
            GUIButtonPlaceholder place = Placeholder;
            if (place == kButtonPlace_InvItemAuto)
            {
                place = ((inv_sz.Width > Width - 6) || (inv_sz.Height > Height - 6)) ? kButtonPlace_InvItemStretch
                                                                                     : kButtonPlace_InvItemCenter;
            }

            Rect inv_rc = (place == kButtonPlace_InvItemStretch)
                              ? RectWH(0 + 3, 0 + 3, Width - 6, Height - 6)
                              : RectWH(0 + Width / 2 - inv_sz.Width / 2, 0 + Height / 2 - inv_sz.Height / 2,
                                       inv_sz.Width, inv_sz.Height);
            rc = SumRects(rc, inv_rc);
        }
    }
    // Optionally merge with the button text
    if (!IsImageButton() || ((Placeholder == kButtonPlace_None) && !IsUnnamed))
    {
        PrepareTextToDraw();
        Rect frame = InnerRect;
        if (Pushed && MouseOver)
        {
            frame = frame.MoveBy(frame, 1, 1);
        }

        Rect text_rc = IsWrapText() ? GUI::CalcTextGraphicalRect(Lines.GetVector(), Lines.Count(), Font,
                                                                 get_font_linespacing(Font), frame, TextAlignment)
                                    : GUI::CalcTextGraphicalRect(TextToDraw, Font, frame, TextAlignment);
        rc = SumRects(rc, text_rc);
    }
    return rc;
}

void GUIButton::Draw(Bitmap *ds, int x, int y)
{
    // A non-clickable button is, in effect, just a label.
    // When the GUI is disabled, the user should not get the message that
    // the button is now unclickable since it had never been in the first place.
    bool const has_interaction = IsClickable() || HasAction();
    const bool draw_disabled = GUI::ShouldDrawDisabled(this) && has_interaction;

    // TODO: should only change properties in reaction to particular events
    if (CurrentImage <= 0 || draw_disabled)
        CurrentImage = NormalImage;

    // No need to check Image after the assignment directly above
    if (CurrentImage > 0)
    {
        DrawImageButton(ds, x, y, draw_disabled);
    }
    else
    {
        DrawTextButton(ds, x, y, draw_disabled);
    }
}

void GUIButton::SetClipImage(bool on)
{
    if (on != ((Flags & kGUICtrl_Clip) != 0))
        MarkChanged();
    if (on)
        Flags |= kGUICtrl_Clip;
    else
        Flags &= ~kGUICtrl_Clip;
}

void GUIButton::SetMouseOverImage(int image)
{
    MouseOverImage = image;
    UpdateCurrentImage();
}

void GUIButton::SetNormalImage(int image)
{
    NormalImage = image;
    UpdateCurrentImage();
}

void GUIButton::SetPushedImage(int image)
{
    PushedImage = image;
    UpdateCurrentImage();
}

void GUIButton::SetImages(int normal, int over, int pushed, SpriteTransformFlags flags, int xoff, int yoff)
{
    NormalImage = normal;
    MouseOverImage = over;
    PushedImage = pushed;
    ImageFlags = flags;
    ImageOffsetX = xoff;
    ImageOffsetY = yoff;
    UpdateCurrentImage();
}

void GUIButton::SetImageFlags(SpriteTransformFlags flags)
{
    ImageFlags = flags;
    UpdateCurrentImage();
}

void GUIButton::SetImageOffset(int xoff, int yoff)
{
    ImageOffsetX = xoff;
    ImageOffsetY = yoff;
    UpdateCurrentImage();
}

void GUIButton::SetImageFlip(GraphicFlip flip)
{
    SetImageFlags((SpriteTransformFlags)((ImageFlags & ~kSprTf_FlipXY) | GfxDef::GetFlagsFromFlip(flip)));
}

void GUIButton::SetCurrentImage(int32_t new_image, SpriteTransformFlags flags, int xoff, int yoff)
{
    if (CurrentImage == new_image && CurrentImageFlags == flags && CurrentImageOffsetX == xoff &&
        CurrentImageOffsetY == yoff)
        return;

    CurrentImage = new_image;
    CurrentImageFlags = flags;
    CurrentImageOffsetX = xoff;
    CurrentImageOffsetY = yoff;
    MarkChanged();
}

void GUIButton::SetWrapText(bool on)
{
    if (on != ((Flags & kGUICtrl_WrapText) != 0))
    {
        Flags = (Flags & ~kGUICtrl_WrapText) | kGUICtrl_WrapText * on;
        MarkChanged();
    }
}

bool GUIButton::OnMouseDown()
{
    if (!IsImageButton())
        MarkChanged();
    Pushed = true;
    UpdateCurrentImage();
    return false;
}

void GUIButton::OnMouseEnter()
{
    if (Pushed && !IsImageButton())
        MarkChanged();
    MouseOver = true;
    UpdateCurrentImage();
}

void GUIButton::OnMouseLeave()
{
    if (Pushed && !IsImageButton())
        MarkChanged();
    MouseOver = false;
    UpdateCurrentImage();
}

void GUIButton::OnMouseUp()
{
    if (MouseOver)
    {
        if (GUI::IsGUIEnabled(this) && IsClickable())
            Activated = true;
    }

    if (Pushed && !IsImageButton())
        MarkChanged();
    Pushed = false;
    UpdateCurrentImage();
}

void GUIButton::SetCurrentColors(int bg_color, int border_color, int text_color)
{
    if (CurrentBackColor == bg_color && CurrentBorderColor == border_color && CurrentTextColor == text_color)
        return;

    CurrentBackColor = bg_color;
    CurrentBorderColor = border_color;
    CurrentTextColor = text_color;
    MarkChanged();
}

void GUIButton::UpdateCurrentImage()
{
    int new_image = CurrentImage;
    SpriteTransformFlags new_flags = ImageFlags;
    int new_xoff = 0, new_yoff = 0;
    int new_bg_color = CurrentBackColor;
    int new_border_color = CurrentBorderColor;
    int new_text_color = CurrentTextColor;
    const bool is_dynamic_color = IsDynamicColors();
    const bool is_flat_color = IsFlatStyle();

    if (MouseOver && Pushed && (PushedImage > 0))
    {
        new_image = PushedImage;
    }
    else if (MouseOver && (MouseOverImage > 0))
    {
        new_image = MouseOverImage;
    }
    else
    {
        new_image = NormalImage;
        new_xoff = ImageOffsetX;
        new_yoff = ImageOffsetY;
    }

    if (MouseOver && Pushed && is_dynamic_color)
    {
        new_bg_color = PushedBackColor;
        new_border_color = is_flat_color ? PushedBorderColor : BorderColor;
        new_text_color = PushedTextColor;
    }
    else if (MouseOver && is_dynamic_color)
    {
        new_bg_color = MouseOverBackColor;
        new_border_color = is_flat_color ? MouseOverBorderColor : BorderColor;
        new_text_color = MouseOverTextColor;
    }
    else
    {
        new_bg_color = BackgroundColor;
        new_border_color = BorderColor;
        new_text_color = TextColor;
    }

    SetCurrentImage(new_image, new_flags, new_xoff, new_yoff);
    SetCurrentColors(new_bg_color, new_border_color, new_text_color);
}

void GUIButton::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile(in, gui_version);

    NormalImage = in->ReadInt32();
    MouseOverImage = in->ReadInt32();
    PushedImage = in->ReadInt32();
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    ClickAction[kGUIClickLeft] = (GUIClickAction)in->ReadInt32();
    ClickAction[kGUIClickRight] = (GUIClickAction)in->ReadInt32();
    ClickData[kGUIClickLeft] = in->ReadInt32();
    ClickData[kGUIClickRight] = in->ReadInt32();
    SetText(StrUtil::ReadString(in));
    TextAlignment = (FrameAlignment)in->ReadInt32();

    if (TextColor == 0)
        TextColor = 16; // FIXME: adjust this using GetStandardColor where is safe to access GuiContext

    UpdateCurrentImage();
}

void GUIButton::ReadFromFile_Ext363(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile_Ext363(in, gui_version);

    ButtonFlags = in->ReadInt32();
    BorderShadeColor = in->ReadInt32();
    MouseOverBackColor = in->ReadInt32();
    PushedBackColor = in->ReadInt32();
    MouseOverBorderColor = in->ReadInt32();
    PushedBorderColor = in->ReadInt32();
    MouseOverTextColor = in->ReadInt32();
    PushedTextColor = in->ReadInt32();
    TextOutlineColor = in->ReadInt32();
    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();

    UpdateCurrentImage();
}

void GUIButton::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    GUIControl::ReadFromSavegame(in, svg_ver);
    NormalImage = in->ReadInt32();
    MouseOverImage = in->ReadInt32();
    PushedImage = in->ReadInt32();
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    SetText(StrUtil::ReadString(in));
    TextAlignment = (FrameAlignment)in->ReadInt32();
    // CHECKME: possibly this may be avoided, and currentimage updated according
    // to the button state after load
    CurrentImage = in->ReadInt32();
    int old_paddingx = 0, old_paddingy = 0;
    if (svg_ver >= kGuiSvgVersion_40010)
    {
        old_paddingx = in->ReadInt32();
        old_paddingy = in->ReadInt32();
        // valid since kGuiSvgVersion_40026
        ButtonFlags = in->ReadInt32();
        BorderShadeColor = in->ReadInt32();
    }
    if (svg_ver >= kGuiSvgVersion_40026)
    {
        MouseOverBackColor = in->ReadInt32();
        PushedBackColor = in->ReadInt32();
        MouseOverBorderColor = in->ReadInt32();
        PushedBorderColor = in->ReadInt32();
        MouseOverTextColor = in->ReadInt32();
        PushedTextColor = in->ReadInt32();
        // valid since kGuiSvgVersion_40027
        TextOutlineColor = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
    }
    else
    {
        SetDefaultLooksFor363();

        PaddingX = std::max(0, old_paddingx - 1);
        PaddingY = std::max(0, old_paddingy - 1);
    }

    ImageFlags = (SpriteTransformFlags)in->ReadInt32();

    // Update current state after reading
    Pushed = false;
    MouseOver = false;
    UpdateControlRect(); // in case they had old-style padding
    UpdateCurrentImage();
}

void GUIButton::WriteToSavegame(Stream *out) const
{
    GUIControl::WriteToSavegame(out);
    out->WriteInt32(NormalImage);
    out->WriteInt32(MouseOverImage);
    out->WriteInt32(PushedImage);
    out->WriteInt32(Font);
    out->WriteInt32(TextColor);
    StrUtil::WriteString(GetText(), out);
    out->WriteInt32(TextAlignment);
    out->WriteInt32(CurrentImage);
    // kGuiSvgVersion_40010
    out->WriteInt32(PaddingX);
    out->WriteInt32(PaddingY);
    // valid since kGuiSvgVersion_40026
    out->WriteInt32(ButtonFlags);
    out->WriteInt32(BorderShadeColor);
    // kGuiSvgVersion_40026
    out->WriteInt32(MouseOverBackColor);
    out->WriteInt32(PushedBackColor);
    out->WriteInt32(MouseOverBorderColor);
    out->WriteInt32(PushedBorderColor);
    out->WriteInt32(MouseOverTextColor);
    out->WriteInt32(PushedTextColor);
    // valid since kGuiSvgVersion_40027
    out->WriteInt32(TextOutlineColor);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);
    // since kGuiSvgVersion_400
    out->WriteInt32(ImageFlags);
}

void GUIButton::SetDefaultLooksFor363()
{
    Flags |= kGUICtrl_ShowBorder | kGUICtrl_SolidBack;
    BackgroundColor = 7;
    BorderColor = 15;
    BorderShadeColor = 8;
    TextOutlineColor = 16;
    BorderWidth = 1;
    PaddingX = 1;
    PaddingY = 1;
    UpdateControlRect();
    UpdateCurrentImage();
}

void GUIButton::OnSpriteUpdate(int sprite_num)
{
    // Only mark changed if the current image is notified about,
    // because button will redraw itself anyway when changed to another state
    if (CurrentImage == sprite_num)
        MarkChanged();
}

void GUIButton::OnColorsChanged()
{
    UpdateCurrentImage();
}

void GUIButton::OnTextChanged()
{
    // Active inventory item placeholders
    if (Text.CompareNoCase("(INV)") == 0)
        // Stretch to fit button
        Placeholder = kButtonPlace_InvItemStretch;
    else if (Text.CompareNoCase("(INVNS)") == 0)
        // Draw at actual size
        Placeholder = kButtonPlace_InvItemCenter;
    else if (Text.CompareNoCase("(INVSHR)") == 0)
        // Stretch if too big, actual size if not
        Placeholder = kButtonPlace_InvItemAuto;
    else
        Placeholder = kButtonPlace_None;

    // TODO: find a way to remove this bogus limitation ("New Button" is a valid Text too)
    IsUnnamed = Text.IsEmpty() || Text.Compare("New Button") == 0;
}

void GUIButton::OnTextColorChanged()
{
    UpdateCurrentImage();
}

void GUIButton::DrawImageButton(Bitmap *ds, int x, int y, bool draw_disabled)
{
    if (draw_disabled && GUI::Options.DisabledStyle == kGuiDis_Blackout)
        return; // button should not be shown at all

    assert(CurrentImage >= 0);
    assert(GUI::Context.Spriteset);
    SpriteCache &spriteset = *GUI::Context.Spriteset;

    // NOTE: the CLIP flag only clips the image, not the text
    if (IsClippingImage() && !GUI::Options.ClipControls)
        ds->SetClip(RectWH(x, y, Width, Height));

    if (spriteset.DoesSpriteExist(CurrentImage))
    {
        draw_gui_sprite_flipped(ds, CurrentImage, x + CurrentImageOffsetX, y + CurrentImageOffsetY, kBlend_Normal,
                                GfxDef::GetFlipFromFlags(CurrentImageFlags));
    }

    // Draw active inventory item
    const int gui_inv_pic = GUI::Context.InventoryPic;
    if (Placeholder != kButtonPlace_None && gui_inv_pic >= 0)
    {
        Size inv_sz = Size(get_adjusted_spritewidth(gui_inv_pic), get_adjusted_spriteheight(gui_inv_pic));
        GUIButtonPlaceholder place = Placeholder;
        if (place == kButtonPlace_InvItemAuto)
        {
            place = ((inv_sz.Width > Width - 6) || (inv_sz.Height > Height - 6)) ? kButtonPlace_InvItemStretch
                                                                                 : kButtonPlace_InvItemCenter;
        }

        if (place == kButtonPlace_InvItemStretch)
        {
            ds->StretchBlt(spriteset[gui_inv_pic], RectWH(x + 3, y + 3, Width - 6, Height - 6), kBitmap_Transparency);
        }
        else
        {
            draw_gui_sprite(ds, gui_inv_pic, x + Width / 2 - inv_sz.Width / 2, y + Height / 2 - inv_sz.Height / 2);
        }
    }

    if (draw_disabled)
    {
        // darken the button when disabled
        const Size sz = spriteset.GetSpriteResolution(CurrentImage);
        GUI::DrawDisabledEffect(ds, RectWH(x, y, sz.Width, sz.Height));
    }

    // Don't print Text of (INV) (INVSHR) (INVNS)
    if ((Placeholder == kButtonPlace_None) && !IsUnnamed)
        DrawText(ds, x, y, draw_disabled);

    if (IsClippingImage() && !GUI::Options.ClipControls)
        ds->ResetClip();
}

void GUIButton::DrawText(Bitmap *ds, int x, int y, bool draw_disabled)
{
    // TODO: need to find a way to cache Text prior to drawing;
    // but that will require to update all gui controls when translation is changed in game
    PrepareTextToDraw();

    const color_t outline_color = draw_disabled ? ds->GetCompatibleColor(8) : ds->GetCompatibleColor(TextOutlineColor);
    Rect frame = Rect::MoveBy(InnerRect, x, y);
    if (Pushed && MouseOver && !IsFlatStyle())
    {
        // Move the Text a bit while pushed, but still limit by border bounds;
        // when moved down, allow text to appear on padding, but not the border.
        frame = frame.MoveBy(frame, 1, 1);
        if (IsShowBorder())
            frame = Rect::Clamp(frame, Rect(x + BorderWidth, y + BorderWidth, x + Width - 1 - BorderWidth,
                                            y + Height - 1 + BorderWidth));
    }

    if (GUI::Options.ClipControls)
        ds->SetClip(frame);

    const color_t text_color =
        draw_disabled ? GUI::GetStandardColorForBitmap(8) : ds->GetCompatibleColor(CurrentTextColor);

    if (IsWrapText())
        GUI::DrawTextLinesAligned(ds, Lines.GetVector(), Lines.Count(), Font, get_font_linespacing(Font), text_color,
                                  outline_color, frame, TextAlignment);
    else
        GUI::DrawTextAligned(ds, TextToDraw, Font, text_color, outline_color, frame, TextAlignment);
}

void GUIButton::DrawTextButton(Bitmap *ds, int x, int y, bool draw_disabled)
{
    // Buttons have their own, slightly different, logic for background and border,
    // where they also use "shadow color" to produce pseudo-3D effect.
    // TODO: use color constants instead of literal numbers.
    // TODO: move the bw-compat default color selection to Upgrade GUI process.
    const color_t back_color = (GUI::GameGuiVersion < kGuiVersion_363_04) ? GUI::GetStandardColorForBitmap(7)
                                                                          : ds->GetCompatibleColor(CurrentBackColor);
    const color_t light_color = (GUI::GameGuiVersion < kGuiVersion_363_04) ? GUI::GetStandardColorForBitmap(15)
                                                                           : ds->GetCompatibleColor(CurrentBorderColor);
    const color_t dark_color = (GUI::GameGuiVersion < kGuiVersion_363_04) ? GUI::GetStandardColorForBitmap(8)
                                                                          : ds->GetCompatibleColor(BorderShadeColor);

    // Background rect
    if (IsSolidBackground())
    {
        ds->FillRect(RectWH(x, y, Width, Height), back_color);
    }

    // Border frame
    if (IsShowBorder())
    {
        // Default button: draw a rectangle around it (UNUSED in practice)
        if (Flags & kGUICtrl_Default)
        {
            const color_t def_frame_color = GUI::GetStandardColorForBitmap(16);
            ds->DrawRect(RectWH(x - 1, y - 1, Width + 2, Height + 2), def_frame_color);
        }

        if (IsFlatStyle())
        {
            // Simple border with one color
            for (int i = 0; i < BorderWidth; ++i)
            {
                ds->DrawRect(RectWH(x + i, y + i, Width - i * 2, Height - i * 2), light_color);
            }
        }
        else
        {
            // A composite border with a shadow, for pseudo-3D effect
            color_t draw_color;
            if (!draw_disabled && MouseOver && Pushed)
                draw_color = light_color;
            else
                draw_color = dark_color;

            for (int i = 0; i < BorderWidth; ++i)
            {
                ds->DrawLine(Line(x + i, y + Height - 1 - i, x + Width - 1 - i, y + Height - 1 - i), draw_color);
                ds->DrawLine(Line(x + Width - 1 - i, y + i, x + Width - 1 - i, y + Height - 1 - i), draw_color);
            }

            if (draw_disabled || (MouseOver && Pushed))
                draw_color = dark_color;
            else
                draw_color = light_color;

            for (int i = 0; i < BorderWidth; ++i)
            {
                ds->DrawLine(Line(x + i, y + i, x + Width - 1 - i, y + i), draw_color);
                ds->DrawLine(Line(x + i, y + i, x + i, y + Height - 1 - i), draw_color);
            }
        }
    }

    DrawText(ds, x, y, draw_disabled);
}

} // namespace Common
} // namespace AGS
