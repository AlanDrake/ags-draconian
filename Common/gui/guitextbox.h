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

// Slider event indexes;
// these are used after resolving events map read from game file
enum TextBoxEventID
{
    kTextBoxEvent_OnActivate,
    kNumTextBoxEvents
};

// What the game file holds for a text box
struct GUITextBoxDef
{
    int TextBoxFlags = kTextBox_DefFlags;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUITextBoxDef> Fields();
};

class GUITextBox : public GUITextFieldControl, protected GUITextBoxDef
{
public:
    GUITextBox();

    // The record of type R that this text box holds (its definition's or its state's fields at one level)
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
    int GetTextBoxFlags() const { return TextBoxFlags; }

    // Script Events
    // Gets a events schema corresponding to this object's type
    static const ScriptEventSchema &GetEventSchema() { return GUITextBox::_eventSchema; }
    const ScriptEventSchema *GetTypeEventSchema() const override { return &GUITextBox::_eventSchema; }

    // Operations
    Rect CalcGraphicRect(bool clipped) override;
    void Draw(Bitmap *ds, int x = 0, int y = 0) override;

    // Events
    bool OnKeyPress(const KeyInput &ki) override;

    // Serialization
    void ReadFromFile(Stream *in, GuiVersion gui_version) override;
    void ReadFromFile_Ext363(Stream *in, GuiVersion gui_version) override;
    void ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver) override;
    void WriteToSavegame(Stream *out) const override;

    // Upgrades the GUI control to default looks for 3.6.3
    void SetDefaultLooksFor363() override;

private:
    void DrawTextBoxContents(Bitmap *ds, int x, int y);

    // Script events schema
    static ScriptEventSchema _eventSchema;
};

} // namespace Common
} // namespace AGS
