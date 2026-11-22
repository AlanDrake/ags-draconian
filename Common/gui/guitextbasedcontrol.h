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
//
// GUITextBasedControl is a parent class for controls that have any kind of
// text. It controls the generic text appearance.
// GUITextFieldControl is a parent class for controls which text is represented
// by a single text property (label, button, and alike).
//
//=============================================================================
#pragma once

#include "gui/guicontrol.h"
#include "util/string.h"

namespace AGS
{
namespace Common
{

// What the game file holds for the text of a control: its look
struct GUITextStyleDef
{
    int Font = 0;
    color_t TextColor = 0;
    color_t TextOutlineColor = 0;
    FrameAlignment TextAlignment = kAlignTopLeft;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUITextStyleDef> Fields();
};

// What the text of a control has only during play
struct GUITextStyleState
{
    // prepared text buffer/cache
    // TODO: cache split lines instead?
    String TextToDraw;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUITextStyleState> Fields();
};

class GUITextBasedControl : public GUIControl, protected GUITextStyleDef, protected GUITextStyleState
{
public:
    ~GUITextBasedControl() override = default;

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
    int GetFont() const { return Font; }
    void SetFont(int font);
    int GetTextColor() const { return TextColor; }
    void SetTextColor(int color);
    int GetTextOutlineColor() const { return TextOutlineColor; }
    void SetTextOutlineColor(int color);
    FrameAlignment GetTextAlignment() const { return TextAlignment; }
    void SetTextAlignment(FrameAlignment align);

protected:
    GUITextBasedControl(const ScriptEventSchema *schema);
    // Reports that the text color has changed
    virtual void OnTextColorChanged() { /* do nothing */ };
    // Reports that the text font has changed
    virtual void OnTextFontChanged() { /* do nothing */ };
};

// What the game file holds for a control whose text is one property
struct GUITextDef
{
    // Text property set by user
    String Text;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUITextDef> Fields();
};

class GUITextFieldControl : public GUITextBasedControl, protected GUITextDef
{
public:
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

    // Gets control's text property
    const String &GetText() const { return Text; }
    void SetText(const String &text);

protected:
    GUITextFieldControl(const ScriptEventSchema *schema);
    // Reports that the new text is set to let child classes react to this change
    virtual void OnTextChanged() { /* do nothing */ };
};

} // namespace Common
} // namespace AGS
