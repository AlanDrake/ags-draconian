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

#include "game/runtime_defines.h"
#include "platform/types.h"

// Forward declaration
namespace AGS
{
namespace Common
{
class Stream;
}
} // namespace AGS

struct AnimatingGUIButton
{
    // index into Game::GuiButtons array, GUI, button
    short buttonid = -1, ongui = -1, onguibut = -1;
    // current animation status
    uint16_t view = 0, loop = 0, frame = 0;
    ViewAnimateParams anim;
    short wait = 0;

    // Reads and writes the animation as the "GUI" block holds it (savegame_blocks.cpp)
    void ReadFromSavegame(AGS::Common::Stream *in);
    void WriteToSavegame(AGS::Common::Stream *out) const;
};
