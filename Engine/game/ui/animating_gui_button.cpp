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
#include "game/ui/animating_gui_button.h"

#include "util/field_table.h"

using namespace AGS::Common;

namespace
{

// An animation is saved whole; the reader checks its indices against the game's lists (savegame_blocks.cpp)
constexpr FieldRow<AnimatingGUIButton> kAnimatingGUIButtonFields[] = {
    Field<&AnimatingGUIButton::ButtonID>("ButtonID"),   Field<&AnimatingGUIButton::GuiID>("GuiID"),
    Field<&AnimatingGUIButton::ControlID>("ControlID"), Field<&AnimatingGUIButton::View>("View"),
    Field<&AnimatingGUIButton::Loop>("Loop"),           Field<&AnimatingGUIButton::Frame>("Frame"),
    Field<&AnimatingGUIButton::Anim>("Anim"),           Field<&AnimatingGUIButton::Wait>("Wait"),
};
static_assert(FieldsCoverStruct(kAnimatingGUIButtonFields),
              "AnimatingGUIButton: a field has no row in kAnimatingGUIButtonFields");

} // namespace

FieldTable<AnimatingGUIButton> AnimatingGUIButton::Fields()
{
    return {"ButtonAnimation", kAnimatingGUIButtonFields};
}
