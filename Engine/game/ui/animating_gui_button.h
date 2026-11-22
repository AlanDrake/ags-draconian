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
// Description of a button animation; stored separately from the GUI button.
//
//=============================================================================
#pragma once

#include <cstdint>

#include "game/anim_flow.h"

namespace AGS
{
namespace Common
{
template <typename T>
struct FieldTable;
} // namespace Common
} // namespace AGS

// A save holds every animation whole, as a record of the "GUI" block (savegame_blocks.cpp)
struct AnimatingGUIButton
{
    short ButtonID = -1;  // index into Game::GuiButtons
    short GuiID = -1;     // the button's GUI
    short ControlID = -1; // the button's index among its GUI's controls
    // current animation status
    uint16_t View = 0;
    uint16_t Loop = 0;
    uint16_t Frame = 0;
    ViewAnimateParams Anim;
    short Wait = 0; // game loops left before the next frame

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<AnimatingGUIButton> Fields();
};
