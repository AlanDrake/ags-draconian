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

#include "gfx/bitmap.h"
#include "gui/guidefines.h"
#include "gui/guiobject.h"
#include "util/string.h"

struct KeyInput;


namespace AGS
{
namespace Common
{

// What the game file holds for every GUI control
struct GUIControlDef
{
    int ParentID = -1; // id of parent GUI

    uint32_t Flags = kGUICtrl_DefFlags; // generic style and behavior flags
    // TODO: background color, border setup, padding - can be moved to GUIObject,
    // and shared with GUIMain?
    int BackgroundColor = 0;
    int BorderColor = 0;
    int BorderWidth = 0;
    int PaddingX = 0;
    int PaddingY = 0;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIControlDef> Fields();
};

// What every GUI control has only during play
struct GUIControlState
{
    Rect InnerRect;         // control's contents rect (excludes border + padding)
    bool Activated = false; // signals user interaction

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIControlState> Fields();
};

class GUIControl : public GUIObject, protected GUIControlDef, protected GUIControlState
{
public:
    ~GUIControl() override = default;

    // The record of type R that this control holds (its definition's or its state's fields at one level)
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
    int GetParentID() const { return ParentID; }
    void SetParentID(int parent_id);

    bool IsClickable() const override { return (Flags & kGUICtrl_Clickable) != 0; }
    bool IsDeleted() const { return (Flags & kGUICtrl_Deleted) != 0; }
    bool IsEnabled() const override { return (Flags & kGUICtrl_Enabled) != 0; }
    bool IsTranslated() const { return (Flags & kGUICtrl_Translated) != 0; }
    bool IsVisible() const override { return (Flags & kGUICtrl_Visible) != 0; }
    bool IsWrapText() const { return (Flags & kGUICtrl_WrapText) != 0; }
    bool IsShowBorder() const { return (Flags & kGUICtrl_ShowBorder) != 0; }
    bool IsSolidBackground() const { return (Flags & kGUICtrl_SolidBack) != 0; }
    void SetClickable(bool on) override;
    void SetEnabled(bool on) override;
    void SetTranslated(bool on);
    void SetVisible(bool on) override;
    void SetShowBorder(bool on);
    void SetSolidBackground(bool on);
    int GetBackColor() const { return BackgroundColor; }
    void SetBackColor(int color);
    int GetBorderColor() const { return BorderColor; }
    void SetBorderColor(int color);
    int GetBorderWidth() const { return BorderWidth; }
    void SetBorderWidth(int border_width);
    int GetPaddingX() const { return PaddingX; }
    void SetPaddingX(int padding_x);
    int GetPaddingY() const { return PaddingY; }
    void SetPaddingY(int padding_y);
    bool IsActivated() const { return Activated; }
    void SetActivated(bool on);

    // Compatibility: should the control's graphic be clipped to its x,y,w,h
    virtual bool IsContentClipped() const { return true; }

    // Operations
    // FIXME: it was a mistake to have coordinate origin as arguments to this method,
    // as this is bug prone when writing drawing code. Use sub-bitmaps when drawing controls instead.
    // -- there's going to be extra problem with non-clipped controls mode though. In this case
    // we might need another "bitmap draw mode" where it only offsets coordinates zero, but does not
    // constraint the drawing (like sub-bitmaps normally do).
    virtual void Draw(Bitmap *ds, int x = 0, int y = 0)
    {
        (void)ds;
        (void)x;
        (void)y;
    }
    // Gets whether the *local GUI coordinates* are over this control
    bool IsOverControl(int x, int y, int leeway) const;
    // Update visual state; forces control to recalculate its elements.
    virtual void UpdateVisualState();
    // The inner rectangle, with what the control's type computes from it (OnContentRectChanged: an inventory window's
    // cells, a list box's or a slider's metrics), and the graphic space
    void UpdateDerivedValues() override;

    // Events
    // Key pressed for control; returns if handled
    virtual bool OnKeyPress(const KeyInput &) { return false; }
    // Mouse button down - return 'True' to lock focus
    virtual bool OnMouseDown() { return false; }
    // Mouse moves onto control
    virtual void OnMouseEnter() {}
    // Mouse moves off control
    virtual void OnMouseLeave() {}
    // Mouse moves over control - x,y relative to gui
    virtual void OnMouseMove(int /*mx*/, int /*my*/) {}
    // Mouse button up
    virtual void OnMouseUp() {}

    // Serialization
    virtual void ReadFromFile(Stream *in, GuiVersion gui_version);
    virtual void ReadFromFile_Ext363(Stream *in, GuiVersion gui_version);

    // Upgrades the GUI control to default looks for 3.6.3
    virtual void SetDefaultLooksFor363() { /* do nothing */ }

    // Marks object as graphically changed.
    // NOTE: this only matters if object's own graphic changes (content, size etc),
    // but not its state (visible) or texture drawing mode (transparency, etc).
    void MarkChanged() override;
    // Notifies parent GUI that this control has changed its visual state
    void MarkVisualStateChanged() override;
    // Notifies parent GUI that this control has changed its location (pos, size)
    void MarkPositionChanged(bool self_changed, bool transform_changed) override;
    // Notifies parent GUI that this control's interactive state has changed
    void MarkStateChanged(bool self_changed, bool parent_changed);

protected:
    GUIControl(const ScriptEventSchema *schema);

    // Reports that any of the basic colors have changed,
    // to let child control handle this according to their needs
    virtual void OnColorsChanged();
    // Internal control's region (content region) was resized
    virtual void OnContentRectChanged();
    // Object was resized; derived classes may override this and implement
    // their own additional handling
    void OnResized() override;

    // Overridable routine to determine whether the coordinates is over the control;
    // coordinates are guaranteed to be transformed to the control's local cs
    virtual bool IsOverControlImpl(int x, int y, int leeway) const;

    // Draws control frame box, using common border and background settings
    void DrawControlFrame(Bitmap *ds, int x, int y);
    // Updates control's inner region and marks for redraw
    void UpdateControlRect();
};

} // namespace Common
} // namespace AGS
