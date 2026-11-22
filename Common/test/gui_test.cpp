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
#include <array>

#include "gtest/gtest.h"
#include "gui/guimain.h"
#include "util/field_table.h"

using namespace AGS::Common;

TEST(GUI, RecordTablesAreDistinct)
{
    EXPECT_TRUE(FieldsAreDistinct(GUIObjectDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIObjectState()));
    EXPECT_TRUE(FieldsAreDistinct(GUIDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIState()));
    EXPECT_TRUE(FieldsAreDistinct(GUIControlDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIControlState()));
    EXPECT_TRUE(FieldsAreDistinct(GUITextStyleDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUITextStyleState()));
    EXPECT_TRUE(FieldsAreDistinct(GUITextDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIButtonDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIButtonState()));
    EXPECT_TRUE(FieldsAreDistinct(GUILabelState()));
    EXPECT_TRUE(FieldsAreDistinct(GUIInvWindowDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIInvWindowState()));
    EXPECT_TRUE(FieldsAreDistinct(GUIListBoxDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUIListBoxState()));
    EXPECT_TRUE(FieldsAreDistinct(GUISliderDef()));
    EXPECT_TRUE(FieldsAreDistinct(GUISliderState()));
    EXPECT_TRUE(FieldsAreDistinct(GUITextBoxDef()));
}

// The records hold what the accessors give, at every level, and the values the constructors gave before the records
TEST(GUI, ControlsHoldTheirRecords)
{
    GUIButton button;
    button.MutableRecord<GUIObjectDef>().X = 12;
    button.MutableRecord<GUIControlDef>().BorderWidth = 3;
    button.MutableRecord<GUITextDef>().Text = "Hi";
    EXPECT_EQ(12, button.GetX());
    EXPECT_EQ(3, button.GetBorderWidth());
    EXPECT_STREQ("Hi", button.GetText().GetCStr());
    EXPECT_EQ(kAlignTopCenter, button.Record<GUITextStyleDef>().TextAlignment);
    EXPECT_EQ(8, button.GetBorderShadeColor());
    EXPECT_EQ(kGUIAction_RunScript, button.GetClickAction(kGUIClickLeft));
    EXPECT_EQ(kGUIAction_RunScript, button.GetClickAction(kGUIClickRight));
    EXPECT_EQ(0, button.GetClickData(kGUIClickLeft));
    EXPECT_EQ(0, button.GetClickData(kGUIClickRight));

    GUISlider slider;
    EXPECT_EQ(16, slider.GetBackColor());
    EXPECT_EQ(7, slider.GetHandleColor());
    EXPECT_EQ(8, slider.GetBorderShadeColor());
    EXPECT_EQ(0, slider.Record<GUISliderState>().HandleRange);

    GUIMain gui;
    gui.MutableRecord<GUIDef>().Padding = 5;
    EXPECT_EQ(5, gui.GetPadding());
    EXPECT_EQ(-1, gui.Record<GUIState>().MouseOverControl);
}

TEST(GUI, TextOutlineColorIsNotTheTextColor)
{
    // the getter returned the text's colour (upstream's too): a script read back TextColor from TextOutlineColor
    GUILabel label;
    label.SetTextColor(5);
    label.SetTextOutlineColor(9);
    EXPECT_EQ(5, label.GetTextColor());
    EXPECT_EQ(9, label.GetTextOutlineColor());
}

TEST(GUI, LabelMacros)
{
    GUI::DataVersion = kGameVersion_Current;
    GUI::GameGuiVersion = kGuiVersion_Current;
    GUI::Context.GameTitle = "My Game";
    GUI::Context.Overhotspot = "Location Name";

    struct MacroTestCase
    {
        String Input;
        String Output;
        int LabelMacroType = kLabelMacro_None;
    };

    const std::array<MacroTestCase, 30> findmacrotest = {{
        // Empty string
        {"", "", kLabelMacro_None},
        // Random no-macro string
        {"abcdefghijk", "abcdefghijk", kLabelMacro_None},
        // Simple macro strings
        {"@gamename@", "My Game", kLabelMacro_Gamename},
        {"@GAMENAME@", "My Game", kLabelMacro_Gamename},
        {"@overhotspot@", "Location Name", kLabelMacro_Overhotspot},
        {"@OVERHOTSPOT@", "Location Name", kLabelMacro_Overhotspot},
        // Combination of macros
        {"@gamename@;@overhotspot@", "My Game;Location Name", kLabelMacro_Gamename | kLabelMacro_Overhotspot},
        // Literal macro-symbols
        {"@", "@", kLabelMacro_None},
        {"@@", "@@", kLabelMacro_None},
        {"a@@@@b", "a@@@@b", kLabelMacro_None},
        // Macros surrounded by literal macro-symbols
        {"@@gamename@", "@My Game", kLabelMacro_Gamename},
        {"@@@overhotspot@@", "@@Location Name@", kLabelMacro_Overhotspot},
        // Macros surrounded by other text
        {"before@gamename@after", "beforeMy Gameafter", kLabelMacro_Gamename},
        {"before@overhotspot@mid@gamename@after", "beforeLocation NamemidMy Gameafter",
         kLabelMacro_Gamename | kLabelMacro_Overhotspot},
        // Not a macro
        {"@abc@", "@abc@", kLabelMacro_None},
        // Misspelled macro
        {"@gamenam@", "@gamenam@", kLabelMacro_None},
        {"@gamename1@", "@gamename1@", kLabelMacro_None},
        // Malformed macro
        {"@gamename", "@gamename", kLabelMacro_None},
        {"gamename@", "gamename@", kLabelMacro_None},
        // Macros surrounded by non-macros
        {"@before@gamename@after@", "@beforeMy Gameafter@", kLabelMacro_Gamename},
        {"@before@overhotspot@mid@gamename@after@", "@beforeLocation NamemidMy Gameafter@",
         kLabelMacro_Gamename | kLabelMacro_Overhotspot},
        {"@before@@gamename@@after@", "@before@My Game@after@", kLabelMacro_Gamename},
        {"@before@@overhotspot@@mid@@gamename@@after@", "@before@Location Name@mid@My Game@after@",
         kLabelMacro_Gamename | kLabelMacro_Overhotspot},
    }};

    for (const auto &test : findmacrotest)
    {
        const GUILabelMacro res = GUI::FindLabelMacros(test.Input);
        const String res2 = GUI::ResolveMacroTokens(test.Input);
        ASSERT_TRUE(res == test.LabelMacroType) << "input text: " << test.Input.GetCStr();
        ASSERT_TRUE(res2 == test.Output) << "input text: " << test.Input.GetCStr();
    }
}
