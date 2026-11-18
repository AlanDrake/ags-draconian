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

#include "game/save/savegame.h"
#include "util/stream.h"

namespace AGS
{

namespace Common
{
struct Interaction;
}

namespace Engine
{

using Common::Stream;
using Common::Interaction;

struct PreservedParams;
struct RestoredData;

// The legacy save format: the components that engines before the save revisions wrote (SavegameVersion), after the
// legacy signature. This engine reads them and writes none; the reader never gains a field.
namespace SavegameComponents
{
// Reads the components of the stream that select_cmp selects into the game state and r_data;
// the others are skipped. pp holds the state kept from before the restore. Stops at the first
// component that fails, and returns its error with the component name, version and offset.
HSaveError ReadAll(Stream *in, SavegameVersion svg_version, SaveCmpSelection select_cmp, const PreservedParams &pp,
                   RestoredData &r_data);
// Prescans the selected components that have a prescan handler (the others are skipped), gathering
// data counts into r_data and asserting that they match the game; does *not* keep any actual game data.
HSaveError PrescanAll(Stream *in, SavegameVersion svg_version, SaveCmpSelection select_cmp, const PreservedParams &pp,
                      RestoredData &r_data);

// A legacy component whose data a block of the save revisions carries (savegame_blocks.cpp): the bytes of the component
// at its last version, written and read by the component's own functions. A carried block is never changed: when what
// it holds changes, it is replaced by a block of records, and its component's writer is deleted.
struct CarriedComponent
{
    // Writes the component's data
    HSaveError (*Write)(Stream *out) = nullptr;
    // Read and Prescan take the data at Version; data_size is what they are given (SavegameComponents::ReadAll); Prescan
    // is null for a component that has none (the block is then skipped by a prescan)
    HSaveError (*Read)(Stream *in, int32_t version, soff_t data_size, const PreservedParams &pp,
                       RestoredData &r_data) = nullptr;
    HSaveError (*Prescan)(Stream *in, int32_t version, soff_t data_size, const PreservedParams &pp,
                          RestoredData &r_data) = nullptr;
    int32_t Version = 0; // the component's last version
};
// The functions of the legacy component of that name whose selection flags are these ("Dynamic Sprites" has two); a
// CarriedComponent without a writer if there is no such component, or if its data is not carried any more
CarriedComponent FindCarriedComponent(const String &name, SaveCmpSelection selection);
} // namespace SavegameComponents

} // namespace Engine
} // namespace AGS
