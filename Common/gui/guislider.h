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

#include "gui/guicontrol.h"

namespace AGS
{
namespace Common
{

// Slider event indexes;
// these are used after resolving events map read from game file
enum SliderEventID
{
    kSliderEvent_OnChange,
    kNumSliderEvents
};

// What the game file holds for a slider
struct GUISliderDef
{
    int MinValue = 0;
    int MaxValue = 0;
    int Value = 0;
    int BackgroundImage = 0;
    int HandleImage = 0;
    int HandleOffset = 0;
    int HandleColor = 7;
    int BorderShadeColor = 8;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUISliderDef> Fields();
};

// What a slider has only during play
struct GUISliderState
{
    bool IsMousePressed = false;
    // Cached coordinates of slider bar; in relative coords
    Rect CachedBar;
    // Cached coordinates of slider handle; in relative coords
    Rect CachedHandle;
    // The length of the handle movement range, in pixels
    int HandleRange = 0;
    // Geometric range of the handle, between minimal and maximal position
    Rect HandleGraphRange;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUISliderState> Fields();
};

class GUISlider : public GUIControl, protected GUISliderDef, protected GUISliderState
{
public:
    GUISlider();

    // The record of type R that this slider holds (its definition's or its state's fields at one level)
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
    int GetMinValue() const { return MinValue; }
    void SetMinValue(int minval);
    int GetMaxValue() const { return MaxValue; }
    void SetMaxValue(int maxval);
    int GetValue() const { return Value; }
    void SetValue(int value);
    int GetBgImage() const { return BackgroundImage; }
    void SetBgImage(int image);
    int GetHandleColor() const { return HandleColor; }
    void SetHandleColor(int color);
    int GetHandleImage() const { return HandleImage; }
    void SetHandleImage(int image);
    int GetHandleOffset() const { return HandleOffset; }
    void SetHandleOffset(int offset);
    int GetBorderShadeColor() const { return BorderShadeColor; }
    void SetBorderShadeColor(int color);
    // Tells if the slider is horizontal (otherwise - vertical)
    bool IsHorizontal() const;
    // Compatibility: sliders are not clipped as of 3.6.0
    bool IsContentClipped() const override { return false; }

    // Script Events
    // Gets a events schema corresponding to this object's type
    static const ScriptEventSchema &GetEventSchema() { return GUISlider::_eventSchema; }
    const ScriptEventSchema *GetTypeEventSchema() const override { return &GUISlider::_eventSchema; }

    // Operations
    Rect CalcGraphicRect(bool clipped) override;
    void Draw(Bitmap *ds, int x = 0, int y = 0) override;
    void UpdateVisualState() override;

    // Events
    bool OnMouseDown() override;
    void OnMouseMove(int mx, int my) override;
    void OnMouseUp() override;
    void OnResized() override;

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
    // Overridable routine to determine whether the coordinates is over the control;
    // coordinates are guaranteed to be transformed to the control's local cs
    bool IsOverControlImpl(int x, int y, int leeway) const override;
    // Internal control's region (content region) was resized
    void OnContentRectChanged() override;

    // Updates dynamic metrics and positions of elements
    void UpdateMetrics();

    // Script events schema
    static ScriptEventSchema _eventSchema;
};

} // namespace Common
} // namespace AGS
