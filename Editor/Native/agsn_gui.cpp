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
#include <cstring>
#include <memory>
#include <vector>

#include "agsn_internal.h"
#include "editor_drawing.h"
#include "gui/guibutton.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "gui/guilistbox.h"
#include "gui/guimain.h"
#include "gui/guislider.h"
#include "gui/guitextbox.h"
#include "util/string_utils.h"

using AGS::Common::Bitmap;
using AGS::Common::Error;
using AGS::Common::GUIButton;
using AGS::Common::GUIControl;
using AGS::Common::GUIInvWindow;
using AGS::Common::GUILabel;
using AGS::Common::GUIListBox;
using AGS::Common::GUIMain;
using AGS::Common::GUIRefCollection;
using AGS::Common::GUISlider;
using AGS::Common::GUITextBox;
using AGS::Common::HError;
using AGS::Common::PixelBuffer;
using AGS::Common::PixelFormat;
using AGS::Common::String;
using AGS::Common::kPxFmt_A8R8G8B8;
using AGS::Common::kPxFmt_Indexed8;
using AGS::Common::kPxFmt_R5G6B5;
using AgsNative::GuardHandle;
using AgsNative::Require;
using AgsNative::RequireFontAndOutline;
namespace BitmapHelper = AGS::Common::BitmapHelper;
namespace StrUtil = AGS::Common::StrUtil;

namespace
{

// A text property as the project has it, as the bridge's TextConverter::ConvertTextProperty makes it: the escapes
// read, "\[" kept as it is
String GUITextFromProject(const char *text)
{
    if (!text)
        return String();
    String str = text;
    str.Replace("\\[", "\\\\[");
    return StrUtil::Unescape(str);
}

// The controls of a GUI, which GUIMain points at
struct GUIControls
{
    std::vector<GUIButton> Buttons;
    std::vector<GUIInvWindow> InvWindows;
    std::vector<GUILabel> Labels;
    std::vector<GUIListBox> ListBoxes;
    std::vector<GUISlider> Sliders;
    std::vector<GUITextBox> TextBoxes;
};

void SetUpGUI(GUIMain &gui, const agsn_gui &desc)
{
    if (!desc.is_text_window)
    {
        gui.SetX(desc.x);
        gui.SetY(desc.y);
        gui.SetWidth(desc.width);
        gui.SetHeight(desc.height);
        gui.SetClickable(desc.clickable != 0);
        gui.SetVisible(desc.visible != 0);
        gui.SetPopupAtY(desc.popup_y);
        gui.SetPopupStyle(static_cast<AGS::Common::GUIPopupStyle>(desc.popup_style));
        gui.SetZOrder(desc.z_order);
        gui.SetFgColor(desc.fg_color);
        gui.SetOpacity(desc.opacity);
    }
    else
    {
        gui.SetWidth(desc.width);
        gui.SetHeight(desc.height);
        gui.SetTextWindow(true);
        gui.SetPopupStyle(AGS::Common::kGUIPopupModal);
        gui.SetPadding(desc.padding);
        gui.SetFgColor(desc.fg_color);
    }
    gui.SetBgColor(desc.bg_color);
    gui.SetBgImage(desc.bg_image);
}

void AddButton(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUIButton button;
    button.SetBorderShadeColor(c.border_shade_color);
    button.SetTextColor(c.text_color);
    button.SetTextOutlineColor(c.text_outline_color);
    button.SetMouseOverBackColor(c.mouseover_back_color);
    button.SetPushedBackColor(c.pushed_back_color);
    button.SetMouseOverBorderColor(c.mouseover_border_color);
    button.SetPushedBorderColor(c.pushed_border_color);
    button.SetMouseOverTextColor(c.mouseover_text_color);
    button.SetPushedTextColor(c.pushed_text_color);
    button.SetDynamicColors(c.color_style == AGSN_BUTTON_COLORS_DYNAMIC ||
                            c.color_style == AGSN_BUTTON_COLORS_DYNAMIC_FLAT);
    button.SetFlatStyle(c.color_style == AGSN_BUTTON_COLORS_DYNAMIC_FLAT);
    button.SetFont(c.font);
    button.SetNormalImage(c.image);
    button.SetMouseOverImage(c.mouseover_image);
    button.SetPushedImage(c.pushed_image);
    button.SetTextAlignment(static_cast<::FrameAlignment>(c.text_alignment));
    button.SetWrapText(c.wrap_text != 0);
    button.SetClipImage(c.clip_image != 0);
    button.SetText(GUITextFromProject(c.text));
    controls.Buttons.push_back(button);
    gui.AddControl(AGS::Common::kGUIButton, static_cast<int>(controls.Buttons.size() - 1), &controls.Buttons.back());
}

void AddLabel(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUILabel label;
    label.SetTextColor(c.text_color);
    label.SetTextOutlineColor(c.text_outline_color);
    label.SetFont(c.font);
    label.SetTextAlignment(static_cast<::FrameAlignment>(c.text_alignment));
    label.SetText(GUITextFromProject(c.text));
    controls.Labels.push_back(label);
    gui.AddControl(AGS::Common::kGUILabel, static_cast<int>(controls.Labels.size() - 1), &controls.Labels.back());
}

void AddTextBox(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUITextBox text_box;
    text_box.SetTextColor(c.text_color);
    text_box.SetTextOutlineColor(c.text_outline_color);
    text_box.SetFont(c.font);
    text_box.SetTextAlignment(static_cast<::FrameAlignment>(c.text_alignment));
    controls.TextBoxes.push_back(text_box);
    gui.AddControl(AGS::Common::kGUITextBox, static_cast<int>(controls.TextBoxes.size() - 1),
                   &controls.TextBoxes.back());
}

void AddListBox(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUIListBox list_box;
    list_box.SetTextColor(c.text_color);
    list_box.SetTextOutlineColor(c.text_outline_color);
    list_box.SetFont(c.font);
    list_box.SetSelectedTextColor(c.selected_text_color);
    list_box.SetSelectedBgColor(c.selected_bg_color);
    list_box.SetTextAlignment(static_cast<::FrameAlignment>(c.text_alignment));
    list_box.SetTranslated(c.translated != 0);
    list_box.SetShowArrows(c.show_arrows != 0);
    controls.ListBoxes.push_back(list_box);
    gui.AddControl(AGS::Common::kGUIListBox, static_cast<int>(controls.ListBoxes.size() - 1),
                   &controls.ListBoxes.back());
}

void AddSlider(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUISlider slider;
    slider.SetMinValue(c.min_value);
    slider.SetMaxValue(c.max_value);
    slider.SetValue(c.value);
    slider.SetHandleImage(c.handle_image);
    slider.SetHandleOffset(c.handle_offset);
    slider.SetHandleColor(c.handle_color);
    slider.SetBorderShadeColor(c.border_shade_color);
    slider.SetBgImage(c.bg_image);
    controls.Sliders.push_back(slider);
    gui.AddControl(AGS::Common::kGUISlider, static_cast<int>(controls.Sliders.size() - 1), &controls.Sliders.back());
}

void AddInvWindow(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUIInvWindow inv_window;
    inv_window.SetCharacterID(c.character_id);
    inv_window.SetItemWidth(c.item_width);
    inv_window.SetItemHeight(c.item_height);
    controls.InvWindows.push_back(inv_window);
    gui.AddControl(AGS::Common::kGUIInvWindow, static_cast<int>(controls.InvWindows.size() - 1),
                   &controls.InvWindows.back());
}

void AddTextWindowEdge(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    GUIButton edge;
    edge.SetNormalImage(c.image);
    controls.Buttons.push_back(edge);
    gui.AddControl(AGS::Common::kGUIButton, static_cast<int>(controls.Buttons.size() - 1), &controls.Buttons.back());
}

// What every control has, as ConvertGUIToBinaryFormat sets it after the control's own fields
void SetUpControl(GUIControl &control, const agsn_gui_control &c)
{
    control.SetX(c.x);
    control.SetY(c.y);
    control.SetSize(c.width, c.height);
    control.SetID(c.id);
    control.SetZOrder(c.z_order);
    control.SetSolidBackground(c.solid_background != 0);
    control.SetShowBorder(c.show_border != 0);
    control.SetBackColor(c.back_color);
    control.SetBorderColor(c.border_color);
    control.SetBorderWidth(c.border_width);
    control.SetPaddingX(c.padding_x);
    control.SetPaddingY(c.padding_y);
}

void AddControl(GUIMain &gui, GUIControls &controls, const agsn_gui_control &c)
{
    switch (c.type)
    {
    case AGSN_GUI_BUTTON: AddButton(gui, controls, c); break;
    case AGSN_GUI_LABEL: AddLabel(gui, controls, c); break;
    case AGSN_GUI_TEXTBOX: AddTextBox(gui, controls, c); break;
    case AGSN_GUI_LISTBOX: AddListBox(gui, controls, c); break;
    case AGSN_GUI_SLIDER: AddSlider(gui, controls, c); break;
    case AGSN_GUI_INVWINDOW: AddInvWindow(gui, controls, c); break;
    case AGSN_GUI_TEXTWINDOWEDGE: AddTextWindowEdge(gui, controls, c); break;
    default: throw Error(AGSN_E_INVALID_ARG, "Unknown control type %d.", c.type);
    }
    SetUpControl(*gui.GetControl(gui.GetControlCount() - 1), c);
}

bool UsesFont(const agsn_gui_control &c)
{
    return c.type == AGSN_GUI_BUTTON || c.type == AGSN_GUI_LABEL || c.type == AGSN_GUI_TEXTBOX ||
           c.type == AGSN_GUI_LISTBOX;
}

// The GUI's sprites in the cache for one draw: the slots are emptied again when it ends, however it ends
class SpritesForDraw
{
public:
    SpritesForDraw() = default;
    SpritesForDraw(const SpritesForDraw &) = delete;
    SpritesForDraw &operator=(const SpritesForDraw &) = delete;
    ~SpritesForDraw()
    {
        for (const int number : _numbers)
            spriteset.DeleteSprite(number);
    }

    void Add(const agsn_gui_sprite &sprite)
    {
        Require(sprite.image != nullptr, "A GUI's sprite has no image.");
        Require(sprite.number >= 0 && sprite.number < AGS::Common::SpriteCache::MAX_SPRITE_INDEX,
                "Unknown sprite number.");
        for (const int number : _numbers)
        {
            if (number == sprite.number)
                throw Error(AGSN_E_INVALID_ARG, "Sprite %d is given twice.", sprite.number);
        }
        const PixelFormat format = sprite.image->Pixels.GetFormat();
        if (format != kPxFmt_Indexed8 && format != kPxFmt_R5G6B5 && format != kPxFmt_A8R8G8B8)
            throw Error(AGSN_E_INVALID_ARG, "Sprite %d is not INDEXED8, R5G6B5 or A8R8G8B8.", sprite.number);
        PixelBuffer pixels = sprite.image->Pixels;
        std::unique_ptr<Bitmap> bitmap(BitmapHelper::CreateBitmap(std::move(pixels)));
        if (!bitmap)
            throw Error(AGSN_E_INTERNAL, "Sprite %d cannot be made a bitmap.", sprite.number);
        _numbers.push_back(sprite.number);
        spriteset.SetSprite(sprite.number, std::move(bitmap));
    }

private:
    std::vector<int> _numbers;
};

} // namespace

extern "C"
{
    AGSN_API agsn_image *agsn_gui_draw(const agsn_gui *gui, const agsn_gui_control *controls, int32_t control_count,
                                       const agsn_gui_sprite *sprites, int32_t sprite_count, int32_t highlight_control,
                                       int32_t control_opacity)
    {
        return GuardHandle(
            [=]() -> agsn_image *
            {
                AgsNative::RequireGame();
                Require(gui != nullptr, "No GUI.");
                Require(gui->width > 0 && gui->height > 0 && gui->width <= 0x4000 && gui->height <= 0x4000,
                        "A GUI is 1 to 16384 pixels a side.");
                Require(control_count >= 0 && (controls != nullptr || control_count == 0), "No controls.");
                Require(sprite_count >= 0 && (sprites != nullptr || sprite_count == 0), "No sprites.");
                Require(highlight_control >= -1 && highlight_control < control_count, "Unknown highlighted control.");
                Require(control_opacity >= 0 && control_opacity <= 255, "An opacity is 0 to 255.");
                Require(gui->opacity >= 0 && gui->opacity <= 255, "An opacity is 0 to 255.");
                for (int32_t i = 0; i < control_count; ++i)
                {
                    if (UsesFont(controls[i]))
                        RequireFontAndOutline(controls[i].font);
                }

                SpritesForDraw drawn_sprites;
                for (int32_t i = 0; i < sprite_count; ++i)
                    drawn_sprites.Add(sprites[i]);

                GUIMain main;
                GUIControls gui_controls;
                SetUpGUI(main, *gui);
                for (int32_t i = 0; i < control_count; ++i)
                    AddControl(main, gui_controls, controls[i]);
                GUIRefCollection refs(gui_controls.Buttons, gui_controls.InvWindows, gui_controls.Labels,
                                      gui_controls.ListBoxes, gui_controls.Sliders, gui_controls.TextBoxes);
                const HError rebuilt = main.RebuildArray(refs);
                if (!rebuilt)
                    throw Error(AGSN_E_INTERNAL, "%s", rebuilt->FullMessage().GetCStr());

                PrepareGUIDrawing();
                SetPreviewContents(gui_controls.ListBoxes, gui_controls.TextBoxes);
                main.SetHighlightControl(highlight_control);
                std::unique_ptr<Bitmap> bitmap = DrawGUIImage(main, control_opacity);
                if (!bitmap)
                    throw Error(AGSN_E_INTERNAL, "The GUI could not be drawn.");

                auto image = std::make_unique<agsn_image>();
                image->Pixels = PixelBuffer(bitmap->GetWidth(), bitmap->GetHeight(), kPxFmt_A8R8G8B8);
                image->SourceFormat = kPxFmt_A8R8G8B8;
                for (int y = 0; y < bitmap->GetHeight(); ++y)
                    std::memcpy(image->Pixels.GetLine(y), bitmap->GetScanLine(y), image->Pixels.GetStride());
                return image.release();
            });
    }

} // extern "C"
