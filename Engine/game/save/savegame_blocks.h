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
// The game data of the save format that this engine writes (SaveRevision; RUNTIME-SPLIT.md 6a, "The design of 5.12"):
// a list of blocks, in the order of the table in savegame_blocks.cpp. A block holds records written from the field
// rows (field_record.h), or carries the data of a component of the legacy format (SavegameComponents::CarriedComponent),
// which rows cannot describe yet or ever (bitmaps, the scripts' data, managed objects, the plugins' bytes).
//
//=============================================================================
#pragma once

#include <vector>

#include "game/save/savegame.h"
#include "util/field_record.h"
#include "util/string.h"

class Game;

namespace AGS
{
namespace Engine
{

struct PreservedParams;
struct RestoredData;

namespace SavegameBlocks
{
// Writes the blocks that select_cmp selects from the current game, each deflated if compress is set, between the list's
// tags; loop_counter is the engine's loop counter (main/game_run.cpp), which the "Game State" block holds. Stops at the
// first block that fails.
// baseline, if not null, is a game started on the current game's definition as a restore starts the game that it reads
// a save into (StartSaveBaseline, savegame_internal.h): an object of an entity list (the characters, inventory items,
// dialogs, mouse cursors, views, audio types) whose every record equals that of the baseline's object of the same index
// is left out, as the reader's game has it so already. With a null baseline every object is written.
HSaveError WriteAll(Stream *out, SaveCmpSelection select_cmp, bool compress, uint32_t loop_counter,
                    const Game *baseline);
// Tells whether a block that select_cmp selects holds an entity list: only then does WriteAll compare with a baseline
bool HoldsEntityLists(SaveCmpSelection select_cmp);
// Reads the blocks of the stream that select_cmp selects into the current game and r_data; the others are skipped by
// their size. pp holds the state kept from before the restore; revision is the save's (a block's reader takes it for a
// layout that changed). Stops at the first block that fails, and returns its error with the block's name and offset.
HSaveError ReadAll(Stream *in, SaveRevision revision, SaveCmpSelection select_cmp, const PreservedParams &pp,
                   RestoredData &r_data);
// Prescans the selected blocks that have a prescan (the others are skipped), gathering the counts into r_data and
// asserting that they match the game, which it does not change
HSaveError PrescanAll(Stream *in, SaveRevision revision, SaveCmpSelection select_cmp, const PreservedParams &pp,
                      RestoredData &r_data);

// The record types of a block of records, for the snapshot of what a save holds (Engine/test/data/save_schema.txt)
struct BlockSchema
{
    String Name;
    // The block's schema, as its writer describes it
    Common::RecordSchema Schema;
    // Each struct that the block stores (whole or as a part), described alone, in the order of the block's schema: the
    // address of its rows, which tells two tables apart, and its schema, whose first type is the struct's
    struct Part
    {
        const void *Table = nullptr;
        Common::RecordSchema Schema;
    };
    std::vector<Part> Parts;
};
// The blocks of records, in block order
std::vector<BlockSchema> DescribeBlocks();
} // namespace SavegameBlocks

} // namespace Engine
} // namespace AGS
