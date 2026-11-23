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
// The fuzz target of the save reader (docs/refactor/PLAN.md 5.13 step 2), for
// libFuzzer: each input is a whole save file, read as a restore and a prescan
// read it, up to where a restore would exchange the games: the signature, the
// description with every part (a save list reads the user text and image too),
// the save read into a new game aside (ReadSaveIntoGame), which is then ended,
// and the game data prescanned (PrescanSaveState). The running game is the
// tests' game (test_game.h), started once as the unit tests start it for a
// restore: no game file, no graphics driver, no engine loop, an empty global
// script; the reads must leave it as it was. A restore's error means that the
// game goes on, so any crash, sanitizer report, exception or exit is a finding.
//
// Built with -DAGS_FUZZ=ON by Clang (Script/linux_jobs.sh fuzz; prepush.py
// --only fuzz), with the engine compiled with -fsanitize=fuzzer-no-link. The
// seeds are saves of the same game, which the unit test
// RoomSaveBlocks.WritesTheFuzzSeedsWhenAsked writes.
//
//=============================================================================
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_init.h"
#include "game/save/savegame.h"
#include "game/save/savegame_internal.h"
#include "gfx/sprite_cache.h"
#include "gui/guimain.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/managed_object_pool.h"
#include "test_game.h"
#include "util/memorystream.h"
#include "util/stream.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// The running game, set up once and kept for the process's life (reachable, so that a leak check does not report it)
struct FuzzGame
{
    EngineServices Services;
    GameDef Def;
    std::unique_ptr<Game> Running;
    std::unique_ptr<TestGame::EmptyScripts> Scripts;

    // As the unit tests start the game that they restore into (RoomSaveBlocks: StartWithSpriteFile, StartForRestore,
    // EmptyScripts), without the sprite file: the sprite cache attached to the game's sprite table and as long as it,
    // the pool emptied, the game started as a new game starts
    FuzzGame()
    {
        EngineServices::SetCurrent(&Services);
        TestGame::MakeDefinition(Def);
        Running = std::make_unique<Game>(Def);
        Game::SetCurrent(Running.get());
        init_sprite_cache();
        Services.Sprites.EnlargeTo(static_cast<sprkey_t>(Def.SpriteInfos.size()) - 1);
        pool.Reset();
        HError err = TestGame::StartWholeGame(*Running);
        if (!err)
            abort();
        Scripts = std::make_unique<TestGame::EmptyScripts>(*Running);
        // what a test sets around a read into a new game (ReadIntoNewGame): the controls clipped, so that no font or
        // sprite is measured, and the GUI's colour depth, which the start reads
        GUI::Options.ClipControls = true;
        GUI::Context.GameColorDepth = 32;
    }
};

FuzzGame *TheGame = nullptr;

} // namespace

// Before the first input, so that the leak check of an input does not count the game's setup. At exit the game's
// managed objects are released, as the unit tests' TearDown does (pool.Reset): the pool's destructor drops them
// without, which the leak check at exit reported
extern "C" int LLVMFuzzerInitialize(int * /*argc*/, char *** /*argv*/)
{
    TheGame = new FuzzGame();
    std::atexit(
        []
        {
            TheGame->Scripts.reset();
            pool.Reset();
        });
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    Game &running = *TheGame->Running;

    const std::vector<uint8_t> bytes(data, data + size);
    Stream in(std::make_unique<VectorStream>(bytes));
    bool is_upstream = false;
    if (!CheckSaveSignature(&in, is_upstream) || is_upstream)
        return 0;
    SaveDataFormat format;
    SavegameDescription desc;
    if (!ReadDescription(&in, format, desc, kSvgDesc_All))
        return 0;
    const soff_t game_data_pos = in.GetPosition();

    // The restore of a game whose script validates a restored save (validate_restored_save), the more permissive one:
    // a save with fewer entities than the game is allowed
    {
        PreservedParams pp(desc);
        FillPreservedParams(pp);
        RestoredData r_data;
        r_data.Result.RestoreFlags = kSaveRestore_AllowMismatchLess;
        std::unique_ptr<Game> incoming = running.NewOnSameDefinition();
        ReadSaveIntoGame(&in, format, kSaveCmp_All, pp, r_data, running, *incoming);
        EndGame(*incoming);
    }

    in.Seek(game_data_pos, kSeekBegin);
    PrescanSaveState(&in, format, desc, kSaveCmp_All);
    return 0;
}
