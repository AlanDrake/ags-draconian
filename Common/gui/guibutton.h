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
#pragma once

#include <vector>

#include "gui/guitextbasedcontrol.h"

namespace AGS
{
namespace Common
{

// Defines button placeholder mode; the mode is set
// depending on special tags found in button text
enum GUIButtonPlaceholder
{
    kButtonPlace_None,
    kButtonPlace_InvItemStretch,
    kButtonPlace_InvItemCenter,
    kButtonPlace_InvItemAuto
};

enum GUIClickMouseButton
{
    kGUIClickLeft = 0,
    kGUIClickRight = 1,
    kNumGUIClicks
};

enum GUIClickAction
{
    kGUIAction_None = 0,
    kGUIAction_SetMode = 1,
    kGUIAction_RunScript = 2,
};

// Button event indexes;
// these are used after resolving events map read from game file
enum ButonEventID
{
    kButtonEvent_OnClick,
    kButtonEvent_OnFrameEvent,
    kNumButtonEvents
};

// What the game file holds for a button
struct GUIButtonDef
{
    uint32_t ButtonFlags = 0u;
    color_t BorderShadeColor = 8;
    color_t MouseOverBackColor = 0;
    color_t PushedBackColor = 0;
    color_t MouseOverBorderColor = 0;
    color_t PushedBorderColor = 0;
    color_t MouseOverTextColor = 0;
    color_t PushedTextColor = 0;
    int NormalImage = -1;
    int MouseOverImage = -1;
    int PushedImage = -1;
    // Click actions for left and right mouse buttons
    // NOTE: only left click is currently in use
    GUIClickAction ClickAction[kNumGUIClicks] = {kGUIAction_RunScript, kGUIAction_RunScript};
    int ClickData[kNumGUIClicks] = {0, 0};

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIButtonDef> Fields();
};

// What a button has only during play
struct GUIButtonState
{
    // TODO: flags for each kind of image?
    SpriteTransformFlags ImageFlags = kSprTf_None;
    int ImageOffsetX = 0;
    int ImageOffsetY = 0;

    bool Pushed = false;
    bool MouseOver = false;

    // Active displayed image (depends on button state)
    int CurrentImage = -1;
    SpriteTransformFlags CurrentImageFlags = kSprTf_None;
    int CurrentImageOffsetX = 0;
    int CurrentImageOffsetY = 0;
    // Active colors (depend on button state)
    color_t CurrentBackColor = 0;
    color_t CurrentBorderColor = 0;
    color_t CurrentTextColor = 0;
    // type of content placeholder, if any
    GUIButtonPlaceholder Placeholder = kButtonPlace_None;
    // A flag indicating unnamed button; this is a convenience trick:
    // buttons are created named "New Button" in the editor, and users
    // often do not clear text when they want a graphic button.
    bool IsUnnamed = true;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIButtonState> Fields();
};

class GUIButton : public GUITextFieldControl, protected GUIButtonDef, protected GUIButtonState
{
public:
    // Default text padding
    static const int DefaultHorPadding = 1;
    static const int DefaultVerPadding = 1;

    GUIButton();

    // The record of type R that this button holds (its definition's or its state's fields at one level)
    template <typename R>
    const R &Record() const
    {
        return *this;
    }
    // The same, to change: for the save reader and the tests only
    template <typename R>
    R &MutableRecord()
    {
        return *this;
    }

    // Properties
    bool IsDynamicColors() const { return ((ButtonFlags & kButton_DynamicColors) != 0); }
    void SetDynamicColors(bool on);
    bool IsFlatStyle() const { return ((ButtonFlags & kButton_FlatStyle) != 0); }
    void SetFlatStyle(bool on);
    int GetMouseOverBackColor() const { return MouseOverBackColor; }
    void SetMouseOverBackColor(int color);
    int GetPushedBackColor() const { return PushedBackColor; }
    void SetPushedBackColor(int color);
    int GetMouseOverBorderColor() const { return MouseOverBorderColor; }
    void SetMouseOverBorderColor(int color);
    int GetPushedBorderColor() const { return PushedBorderColor; }
    void SetPushedBorderColor(int color);
    int GetBorderShadeColor() const { return BorderShadeColor; }
    void SetBorderShadeColor(int color);
    int GetMouseOverTextColor() const { return MouseOverTextColor; }
    void SetMouseOverTextColor(int color);
    int GetPushedTextColor() const { return PushedTextColor; }
    void SetPushedTextColor(int color);

    int GetCurrentImage() const;
    int GetNormalImage() const;
    int GetMouseOverImage() const;
    int GetPushedImage() const;
    GraphicFlip GetImageFlip() const;
    GUIButtonPlaceholder GetPlaceholder() const;
    bool IsImageButton() const;
    bool IsClippingImage() const;
    bool HasAction() const;

    void SetClipImage(bool on);
    void SetMouseOverImage(int image);
    void SetNormalImage(int image);
    void SetPushedImage(int image);
    void SetImages(int normal, int over, int pushed);
    void SetWrapText(bool on);

    GUIClickAction GetClickAction(GUIClickMouseButton button) const;
    int GetClickData(GUIClickMouseButton button) const;
    void SetClickAction(GUIClickMouseButton button, GUIClickAction action, int data);

    // State
    bool IsHighlighted() const { return MouseOver; }
    bool IsPushed() const { return MouseOver && Pushed; }

    // Script Events
    // Gets a events schema corresponding to this object's type
    static const ScriptEventSchema &GetEventSchema() { return GUIButton::_eventSchema; }
    const ScriptEventSchema *GetTypeEventSchema() const override { return &GUIButton::_eventSchema; }

    // Operations
    Rect CalcGraphicRect(bool clipped) override;
    void Draw(Bitmap *ds, int x = 0, int y = 0) override;
    void SetImages(int normal, int over, int pushed, SpriteTransformFlags flags = kSprTf_None, int xoff = 0,
                   int yoff = 0);
    void SetImageFlags(SpriteTransformFlags flags);
    void SetImageFlip(GraphicFlip flip);
    // The offset of the button's images, which the button's view animation sets from its frame (SetImages) and no
    // save holds
    int GetImageOffsetX() const { return ImageOffsetX; }
    int GetImageOffsetY() const { return ImageOffsetY; }
    void SetImageOffset(int xoff, int yoff);

    // Events
    bool OnMouseDown() override;
    void OnMouseEnter() override;
    void OnMouseLeave() override;
    void OnMouseUp() override;

    // Serialization
    void ReadFromFile(Stream *in, GuiVersion gui_version) override;
    void ReadFromFile_Ext363(Stream *in, GuiVersion gui_version) override;
    void ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver) override;
    void WriteToSavegame(Stream *out) const override;

    // Upgrades the GUI control to default looks for 3.6.3
    void SetDefaultLooksFor363() override;

    // Notifies this object about a sprite being modified
    void OnSpriteUpdate(int sprite_num) override;

private:
    // Reports that any of the basic colors have changed;
    // the button will update its current colors depending on its state
    void OnColorsChanged() override;
    // Reports that the new text is set
    void OnTextChanged() override;
    // Reports that the text color has changed
    void OnTextColorChanged() override;

    void DrawImageButton(Bitmap *ds, int x, int y, bool draw_disabled);
    void DrawText(Bitmap *ds, int x, int y, bool draw_disabled);
    void DrawTextButton(Bitmap *ds, int x, int y, bool draw_disabled);
    void PrepareTextToDraw();
    // Update current image and colors depending on the button's state
    void UpdateCurrentImage();
    void SetCurrentImage(int image, SpriteTransformFlags flags, int xoff, int yoff);
    void SetCurrentColors(int bg_color, int border_color, int text_color);

    // Script events schema
    static ScriptEventSchema _eventSchema;
};

} // namespace Common
} // namespace AGS
