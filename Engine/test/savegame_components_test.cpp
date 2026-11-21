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
// Save blocks with game content, which savegame_test.cpp leaves in the empty
// state of an engine without a game: characters, inventory items, dialog
// options, mouse cursors, audio types and the game's options and values with
// non-default state are saved (SavegameBlocks), cleared and restored, and so is
// every saved field of the game state (by its field table); a save made for a
// game with a different number of them is refused, or accepted with the restore
// flags that allow it; prescanning a save counts its content without changing
// the game; the same state saved twice gives the same bytes. Single objects of
// carried blocks restored from a hand-made stream: an animated overlay and a
// room state.
//
//=============================================================================
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "game/audio_clip_type_def.h"
#include "game/customproperties.h"
#include "game/dialog/dialog.h"
#include "game/dialog_def.h"
#include "game/dynobj/script_game.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/inventory_item_def.h"
#include "game/render/screen_overlay.h"
#include "game/save/savegame.h"
#include "game/save/savegame_blocks.h"
#include "game/save/savegame_internal.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "game/world/room_state.h"
#include "gtest/gtest.h"
#include "platform/base/engine_services.h"
#include "util/field_table.h"
#include "util/memorystream.h"
#include "util/stream.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// Tells whether the error, or one that caused it, has this code (component errors wrap their cause)
bool HasErrorCode(const HSaveError &err, SavegameErrorType code)
{
    if (err->Code() == code)
        return true;
    for (PError cause = err->PreviousError(); cause; cause = cause->PreviousError())
    {
        if (cause->Code() == code)
            return true;
    }
    return false;
}

const SaveCmpSelection kCharactersAndItems = static_cast<SaveCmpSelection>(kSaveCmp_Characters | kSaveCmp_InvItems);

// Whether a script cannot set the option (GameDef::GetRestrictedOptions)
bool IsRestrictedOption(int opt)
{
    const auto restricted = GameDef::GetRestrictedOptions();
    return std::find(restricted.begin(), restricted.end(), opt) != restricted.end();
}

// Three variables of the script's "game" object that are flags, at their byte offsets in it (CCScriptGame,
// script_game.cpp)
const struct
{
    const char *Name;
    int Offset;
} kScriptFlags[] = {
    {"no_multiloop_repeat", 72 * sizeof(int32_t)},
    {"disable_antialiasing", 97 * sizeof(int32_t)},
    {"disable_dialog_parser", 102 * sizeof(int32_t)},
};

} // namespace

// Fixture for the savegame components with game content. The engine globals it touches, all reset in TearDown:
// - Game::Characters, game.CharacterCount: the characters
// - game.InventoryItems, game.InventoryItemCount: the inventory items
// - Game::Views, game.ViewCount: the views
// - Game::Dialogs, game.DialogCount: the dialogs
// - game.MouseCursors, game.MouseCursorCount: the mouse cursors
// - game.AudioClipTypes, game.Play.DefaultAudioTypeVolumes: the audio types
// - the game's live options and values that the game state saves (GameSetupFields)
// - EngineServices::Current().SeparateMusicLib
// - game.Play's flags and bits that the tests change (PlayFlags), and the script timers kTestTimers
class SavegameContent : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _separateMusicLib = EngineServices::Current().SeparateMusicLib;
        _gameSetup = GameSetupFields::Get();
        _playFlags = PlayFlags::Get();
    }

    void TearDown() override
    {
        SetCounts(0, 0);
        SetViews(0, 0, 0);
        SetDialogs(0, 0);
        SetCursors(0);
        SetAudioTypes(0);
        _gameSetup.Set();
        _playFlags.Set();
        for (const int timer : kTestTimers)
            SetTimer(timer, 0);
        EngineServices::Current().SeparateMusicLib = _separateMusicLib;
    }

    // The game's live options and values that the game state component saves
    struct GameSetupFields
    {
        std::array<int, GameDef::MAX_OPTIONS> Options = {};
        int PlayerCharacter = 0;
        int DialogBullet = 0;
        int InvHotColor = 0;
        int InvHotCrossColor = 0;
        int InvHotSprite = 0;
        int DefaultLipsyncFrame = 0;

        static GameSetupFields Get()
        {
            Game &game = Game::Current();
            GameSetupFields fields;
            std::copy_n(game.Options, GameDef::MAX_OPTIONS, fields.Options.begin());
            fields.PlayerCharacter = game.PlayerCharacterID;
            fields.DialogBullet = game.DialogBulletSprite;
            fields.InvHotColor = game.InventoryCursorHotspotColor;
            fields.InvHotCrossColor = game.InventoryCursorHotspotCrossColor;
            fields.InvHotSprite = game.InventoryCursorHotspotSprite;
            fields.DefaultLipsyncFrame = game.DefaultLipSyncFrame;
            return fields;
        }

        void Set() const
        {
            Game &game = Game::Current();
            std::copy(Options.begin(), Options.end(), game.Options);
            game.PlayerCharacterID = PlayerCharacter;
            game.DialogBulletSprite = DialogBullet;
            game.InventoryCursorHotspotColor = InvHotColor;
            game.InventoryCursorHotspotCrossColor = InvHotCrossColor;
            game.InventoryCursorHotspotSprite = InvHotSprite;
            game.DefaultLipSyncFrame = DefaultLipsyncFrame;
        }
    };

    // The game state's flags and bits that the tests change
    struct PlayFlags
    {
        int NoMultiLoopRepeat = 0;
        int DisableAntialiasing = 0;
        int DisableDialogParser = 0;
        bool MouseInputEnabled = true;
        bool MouseCursorShown = true;
        bool SpeechHasVoice = false;
        bool SpeechVoiceBlocking = false;
        bool SpeechAlwaysWaitForText = false;

        static PlayFlags Get()
        {
            const GameState &play = Game::Current().Play;
            PlayFlags flags;
            flags.NoMultiLoopRepeat = play.NoMultiLoopRepeat;
            flags.DisableAntialiasing = play.DisableAntialiasing;
            flags.DisableDialogParser = play.DisableDialogParser;
            flags.MouseInputEnabled = play.IsMouseInputEnabled;
            flags.MouseCursorShown = play.IsMouseCursorShown;
            flags.SpeechHasVoice = play.HasSpeechVoice;
            flags.SpeechVoiceBlocking = play.IsSpeechVoiceBlocking;
            flags.SpeechAlwaysWaitForText = play.AlwaysWaitForSpeechText;
            return flags;
        }

        void Set() const
        {
            GameState &play = Game::Current().Play;
            play.NoMultiLoopRepeat = NoMultiLoopRepeat;
            play.DisableAntialiasing = DisableAntialiasing;
            play.DisableDialogParser = DisableDialogParser;
            play.IsMouseInputEnabled = MouseInputEnabled;
            play.IsMouseCursorShown = MouseCursorShown;
            play.HasSpeechVoice = SpeechHasVoice;
            play.IsSpeechVoiceBlocking = SpeechVoiceBlocking;
            play.AlwaysWaitForSpeechText = SpeechAlwaysWaitForText;
        }
    };

    // The script timers that the tests start, stopped in TearDown
    static constexpr int kTestTimers[] = {0, 1, 5, 1000};

    bool _separateMusicLib = false;
    GameSetupFields _gameSetup;
    PlayFlags _playFlags;

    // The game state component of the game as it is
    static std::vector<uint8_t> SaveGameState()
    {
        std::vector<uint8_t> saved;
        std::string error;
        EXPECT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;
        return saved;
    }

    static void RestoreGameState(const std::vector<uint8_t> &saved)
    {
        RestoredData r_data;
        HSaveError err = Restore(saved, kSaveCmp_GameState, r_data);
        EXPECT_TRUE(err) << err->FullMessage().GetCStr();
    }

    // Makes the game's dialogs and their definitions, each with the same number of options, all off; option texts are
    // "Dialog d option o"
    static void SetDialogs(int dialog_count, int option_count)
    {
        Game &game = Game::Current();
        GameDef &game_def = game.MutableDef();
        game_def.Dialogs.clear();
        game_def.Dialogs.resize(dialog_count);
        game_def.DialogCount = dialog_count;
        for (int d = 0; d < dialog_count; ++d)
        {
            game_def.Dialogs[d].Options.resize(option_count);
            for (int o = 0; o < option_count; ++o)
                game_def.Dialogs[d].Options[o].Text = String::FromFormat("Dialog %d option %d", d, o);
        }
        game.Dialogs.clear();
        game.Dialogs.resize(dialog_count);
        for (int d = 0; d < dialog_count; ++d)
            game.Dialogs[d].Options = game_def.Dialogs[d].Options;
    }

    // Resizes the game's mouse cursors, all in their default state
    static void SetCursors(int count)
    {
        Game &game = Game::Current();
        game.MouseCursors.clear();
        game.MouseCursors.resize(count);
        game.MutableDef().MouseCursorCount = count;
    }

    // Resizes the game's audio types, all in their default state with a default volume of 0
    static void SetAudioTypes(int count)
    {
        Game &game = Game::Current();
        game.AudioClipTypes.clear();
        game.AudioClipTypes.resize(count);
        game.Play.DefaultAudioTypeVolumes.clear();
        game.Play.DefaultAudioTypeVolumes.resize(count);
    }

    // Makes the game's views, each with the same number of loops and frames; every frame has a sprite and
    // an event name, so that a save has frame data and strings to step over
    static void SetViews(int view_count, int loop_count, int frame_count)
    {
        Game &game = Game::Current();
        game.Views.clear();
        game.Views.resize(view_count);
        game.MutableDef().ViewCount = view_count;
        for (auto &view : game.Views)
        {
            view.Initialize(loop_count);
            for (auto &loop : view.Loops)
            {
                loop.Initialize(frame_count);
                for (int frame = 0; frame < frame_count; ++frame)
                {
                    loop.Frames[frame].Sprite = 10 + frame;
                    loop.Frames[frame].EventName = String::FromFormat("step%d", frame);
                }
            }
        }
    }

    // Resizes the game's characters and inventory items, all in their default state
    static void SetCounts(int characters, int items)
    {
        Game &game = Game::Current();
        GameDef &game_def = game.MutableDef();
        game.Characters.clear();
        game.Characters.resize(characters);
        game_def.CharacterCount = characters;
        game.InventoryItems.clear();
        game.InventoryItems.resize(items);
        game_def.InventoryItemCount = static_cast<uint16_t>(items);
    }

    // State that no new game has
    static void SetState()
    {
        Game &game = Game::Current();
        const GameDef &game_def = game.Def();
        for (int i = 0; i < game_def.CharacterCount; ++i)
        {
            auto &ch = game.Characters[i];
            ch.X = 100 + i;
            ch.Y = 150 + i;
            ch.Room = 3 + i;
            ch.PreviousRoom = 2;
            ch.View = 4;
            ch.Loop = 2;
            ch.Frame = 1;
            ch.Z = -5;
            ch.ActiveInventory = 1;
            ch.WalkSpeedX = 6;
            ch.Opacity = 128;
            ch.Flags = 0x41;
            ch.Name = String::FromFormat("Character %d", i);
            ch.set_item_quantity(1, 2);
            ch.set_item_quantity(4, 1);
            ch.set_item_quantity(9, 7);
            ch.Inventory = {1, 4, 9};
            ch.Zoom = 80;
            ch.TintRed = 10;
            ch.TintLevel = 50;
            ch.Following = 0;
            ch.PropertyOverrides["Mood"] = "angry";
        }
        for (int i = 0; i < game_def.InventoryItemCount; ++i)
        {
            game.InventoryItems[i].Name = String::FromFormat("Item %d", i);
            game.InventoryItems[i].Sprite = 20 + i;
            game.InventoryItems[i].CursorSprite = 40 + i;
            game.InventoryItems[i].CursorHotspotX = 3;
            game.InventoryItems[i].CursorHotspotY = 4;
            game.InventoryItems[i].PropertyOverrides["Weight"] = "12";
        }
    }

    static bool Save(SaveCmpSelection cmp, std::vector<uint8_t> &buf, std::string &error)
    {
        buf.clear();
        Stream out(std::make_unique<VectorStream>(buf, kStream_Write));
        HSaveError err = SavegameBlocks::WriteAll(&out, cmp, false, 0u, nullptr);
        if (!err)
            error = err->FullMessage().GetCStr();
        return static_cast<bool>(err);
    }

    static HSaveError Restore(const std::vector<uint8_t> &buf, SaveCmpSelection cmp, RestoredData &r_data)
    {
        Stream in(std::make_unique<VectorStream>(buf));
        PreservedParams pp;
        return SavegameBlocks::ReadAll(&in, kSaveRev_Current, cmp, pp, r_data);
    }

    static HSaveError Prescan(const std::vector<uint8_t> &buf, SaveCmpSelection cmp, RestoredData &r_data)
    {
        Stream in(std::make_unique<VectorStream>(buf));
        PreservedParams pp;
        return SavegameBlocks::PrescanAll(&in, kSaveRev_Current, cmp, pp, r_data);
    }
};

TEST_F(SavegameContent, CharactersAndItemsAreRestored)
{
    Game &game = Game::Current();
    SetCounts(3, 2);
    SetState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kCharactersAndItems, saved, error)) << error;

    SetCounts(3, 2);
    RestoredData r_data;
    HSaveError err = Restore(saved, kCharactersAndItems, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (int i = 0; i < 3; ++i)
    {
        const auto &ch = game.Characters[i];
        EXPECT_EQ(100 + i, ch.X);
        EXPECT_EQ(150 + i, ch.Y);
        EXPECT_EQ(3 + i, ch.Room);
        EXPECT_EQ(2, ch.PreviousRoom);
        EXPECT_EQ(4, ch.View);
        EXPECT_EQ(2, ch.Loop);
        EXPECT_EQ(1, ch.Frame);
        EXPECT_EQ(-5, ch.Z);
        EXPECT_EQ(1, ch.ActiveInventory);
        EXPECT_EQ(6, ch.WalkSpeedX);
        EXPECT_EQ(128, ch.Opacity);
        EXPECT_EQ(0x41, ch.Flags);
        EXPECT_STREQ(String::FromFormat("Character %d", i).GetCStr(), ch.Name.GetCStr());
        EXPECT_EQ(2, ch.get_item_quantity(1));
        EXPECT_EQ(1, ch.get_item_quantity(4));
        EXPECT_EQ(7, ch.get_item_quantity(9));
        EXPECT_EQ(0, ch.get_item_quantity(2));
        EXPECT_EQ((std::vector<int>{1, 4, 9}), game.Characters[i].Inventory);
        EXPECT_EQ(80, game.Characters[i].Zoom);
        EXPECT_EQ(10, game.Characters[i].TintRed);
        EXPECT_EQ(50, game.Characters[i].TintLevel);
        EXPECT_STREQ("angry", game.Characters[i].PropertyOverrides["Mood"].GetCStr());
    }
    for (int i = 0; i < 2; ++i)
    {
        EXPECT_STREQ(String::FromFormat("Item %d", i).GetCStr(), game.InventoryItems[i].Name.GetCStr());
        EXPECT_EQ(20 + i, game.InventoryItems[i].Sprite);
        EXPECT_EQ(40 + i, game.InventoryItems[i].CursorSprite);
        EXPECT_EQ(3, game.InventoryItems[i].CursorHotspotX);
        EXPECT_EQ(4, game.InventoryItems[i].CursorHotspotY);
        EXPECT_STREQ("12", game.InventoryItems[i].PropertyOverrides["Weight"].GetCStr());
    }
    EXPECT_EQ(3u, r_data.DataCounts.Characters);
    EXPECT_EQ(2u, r_data.DataCounts.InventoryItems);
}

// A restore gives a character the items that the save lists and no other: an item that the character holds when the
// save is read (one it starts the game with, or one picked up since the save) and that the save does not list is gone
TEST_F(SavegameContent, ItemsThatTheSaveDoesNotListAreNotKept)
{
    Game &game = Game::Current();
    SetCounts(3, 2);
    SetState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kCharactersAndItems, saved, error)) << error;

    SetCounts(3, 2);
    game.Characters[0].set_item_quantity(2, 5);
    game.Characters[1].set_item_quantity(6, 1);
    RestoredData r_data;
    HSaveError err = Restore(saved, kCharactersAndItems, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(0, game.Characters[0].get_item_quantity(2));
    EXPECT_EQ(0, game.Characters[1].get_item_quantity(6));
    EXPECT_EQ(2, game.Characters[0].get_item_quantity(1));
    EXPECT_EQ(1, game.Characters[1].get_item_quantity(4));
    EXPECT_EQ(7, game.Characters[1].get_item_quantity(9));
}

// Every field of a character that is a part of the game's state comes back from a save. The rows of
// CharacterDef and CharacterState say which fields those are, so a field added to either struct is checked
// here without a line of this test changing.
TEST_F(SavegameContent, EveryCharacterFieldIsRestored)
{
    Game &game = Game::Current();
    SetCounts(1, 0);
    AlterFields<CharacterDef>(game.Characters[0]);
    AlterFields<CharacterState>(game.Characters[0]);
    const Character before = game.Characters[0];
    EXPECT_TRUE(FieldsAreDistinct<CharacterState>(before));
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Characters, saved, error)) << error;

    SetCounts(1, 0);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Characters, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();

    std::string lost;
    for (const String &line : DiffFields<CharacterDef>(before, game.Characters[0], false))
        lost += std::string(line.GetCStr()) + "\n";
    for (const String &line : DiffFields<CharacterState>(before, game.Characters[0], false))
        lost += std::string(line.GetCStr()) + "\n";
    EXPECT_EQ("", lost);
}

TEST_F(SavegameContent, SaveWithFewerCharactersIsRefused)
{
    SetCounts(2, 2);
    SetState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Characters, saved, error)) << error;

    SetCounts(3, 2);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Characters, r_data);
    ASSERT_FALSE(err);
    EXPECT_TRUE(HasErrorCode(err, kSvgErr_GameContentAssertion));
    EXPECT_NE(std::string::npos,
              std::string(err->FullMessage().GetCStr()).find("Mismatching number of Characters (game: 3, save: 2)"))
        << err->FullMessage().GetCStr();
}

TEST_F(SavegameContent, SaveWithMoreCharactersIsRefused)
{
    SetCounts(3, 2);
    SetState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Characters, saved, error)) << error;

    SetCounts(2, 2);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Characters, r_data);
    ASSERT_FALSE(err);
    EXPECT_TRUE(HasErrorCode(err, kSvgErr_GameContentAssertion));
}

// A save with fewer characters than the game is read when the restore allows it (a game with validate_restored_save):
// the save's characters are restored, the rest keeps the state it had, a new game's in the engine (ReadSaveIntoGame)
TEST_F(SavegameContent, FewerCharactersAllowedWhenTheRestoreAllowsLess)
{
    Game &game = Game::Current();
    SetCounts(2, 2);
    SetState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Characters, saved, error)) << error;

    SetCounts(3, 2);
    RestoredData r_data;
    r_data.Result.RestoreFlags = kSaveRestore_AllowMismatchLess;
    HSaveError err = Restore(saved, kSaveCmp_Characters, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_NE(0, r_data.Result.RestoreFlags & kSaveRestore_MissingDataInSave);
    EXPECT_FALSE(r_data.Result.FirstMismatchError.IsEmpty());
    EXPECT_EQ(2u, r_data.DataCounts.Characters);
    EXPECT_EQ(101, game.Characters[1].X);
    EXPECT_EQ(0, game.Characters[2].X);
}

TEST_F(SavegameContent, PrescanCountsWithoutRestoring)
{
    Game &game = Game::Current();
    SetCounts(3, 2);
    SetState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kCharactersAndItems, saved, error)) << error;

    SetCounts(3, 2);
    RestoredData r_data;
    HSaveError err = Prescan(saved, kCharactersAndItems, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(3u, r_data.DataCounts.Characters);
    EXPECT_EQ(2u, r_data.DataCounts.InventoryItems);
    // the game is untouched
    EXPECT_EQ(0, game.Characters[0].X);
    EXPECT_TRUE(game.InventoryItems[0].Name.IsEmpty());
}

TEST_F(SavegameContent, PrescanStepsOverViewFrames)
{
    // the prescan counts every loop of every view and their frames, from the counts before the views' records
    SetViews(2, 3, 4);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Views, saved, error)) << error;

    RestoredData r_data;
    HSaveError err = Prescan(saved, kSaveCmp_Views, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(2u, r_data.DataCounts.Views);
    EXPECT_EQ((std::vector<uint32_t>{3u, 3u}), r_data.DataCounts.ViewLoops);
    EXPECT_EQ((std::vector<uint32_t>{12u, 12u}), r_data.DataCounts.ViewFrames);
}

TEST_F(SavegameContent, UnselectedComponentsAreSkipped)
{
    Game &game = Game::Current();
    // a save holds components that the restore leaves out (the components that the game ignores)
    SetCounts(2, 2);
    SetState();
    game.Play.MessageTimeLeft = 4321;
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(static_cast<SaveCmpSelection>(kSaveCmp_GameState | kCharactersAndItems), saved, error)) << error;

    SetCounts(2, 2);
    game.Play.MessageTimeLeft = 0;
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_GameState, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(4321, game.Play.MessageTimeLeft);
    EXPECT_EQ(0, game.Characters[0].X);
    EXPECT_TRUE(game.InventoryItems[0].Name.IsEmpty());
    game.Play.MessageTimeLeft = 0;
}

TEST_F(SavegameContent, RestoreKeepsTheRunningEnginesMusicPack)
{
    // whether an engine has a separate audio pack is the process's (EngineServices), not the game's: a save does not
    // hold it, and the restoring engine keeps its own
    EngineServices &services = EngineServices::Current();
    services.SeparateMusicLib = true;
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;

    services.SeparateMusicLib = false;
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_GameState, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_FALSE(services.SeparateMusicLib);
}

TEST_F(SavegameContent, RestoredCharactersSaveTheSameBytes)
{
    SetCounts(3, 2);
    SetState();
    std::vector<uint8_t> first, second;
    std::string error;
    ASSERT_TRUE(Save(kCharactersAndItems, first, error)) << error;
    SetCounts(3, 2);
    RestoredData r_data;
    HSaveError err = Restore(first, kCharactersAndItems, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ASSERT_TRUE(Save(kCharactersAndItems, second, error)) << error;
    EXPECT_EQ(first.size(), second.size());
    EXPECT_TRUE(first == second);
}

TEST_F(SavegameContent, CharacterAnimationVolumeIsRestored)
{
    Game &game = Game::Current();
    SetCounts(1, 0);
    game.Characters[0].AnimationVolume = 70;
    game.Characters[0].SetAnimating(kAnimFlow_Repeat, kAnimDirBackward, 3, 40);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Characters, saved, error)) << error;

    SetCounts(1, 0);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Characters, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    const ViewAnimateParams &anim = game.Characters[0].GetAnimParams();
    EXPECT_EQ(kAnimFlow_Repeat, anim.Flow);
    EXPECT_EQ(kAnimDirBackward, anim.Direction);
    EXPECT_EQ(3, anim.Delay);
    EXPECT_EQ(70, game.Characters[0].AnimationVolume);
    EXPECT_EQ(40, anim.AudioVolume);
}

TEST_F(SavegameContent, DialogOptionsAreRestored)
{
    Game &game = Game::Current();
    // the flags of every option; the text only of an option whose text was changed (DFLG_TEXTSET)
    SetDialogs(2, 3);
    for (int d = 0; d < 2; ++d)
    {
        auto &opts = game.Dialogs[d].Options;
        opts[0].Flags = DFLG_ON | DFLG_HASBEENCHOSEN;
        opts[1].Flags = DFLG_ON | DFLG_TEXTSET;
        opts[1].Text = String::FromFormat("Changed %d", d);
        opts[2].Flags = DFLG_OFFPERM | DFLG_NOREPEAT;
        game.Dialogs[d].PropertyOverrides["Topic"] = "weather";
    }
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Dialogs, saved, error)) << error;

    SetDialogs(2, 3);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Dialogs, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (int d = 0; d < 2; ++d)
    {
        const auto &opts = game.Dialogs[d].Options;
        EXPECT_EQ(DFLG_ON | DFLG_HASBEENCHOSEN, opts[0].Flags);
        EXPECT_EQ(DFLG_ON | DFLG_TEXTSET, opts[1].Flags);
        EXPECT_EQ(DFLG_OFFPERM | DFLG_NOREPEAT, opts[2].Flags);
        EXPECT_STREQ(String::FromFormat("Dialog %d option 0", d).GetCStr(), opts[0].Text.GetCStr());
        EXPECT_STREQ(String::FromFormat("Changed %d", d).GetCStr(), opts[1].Text.GetCStr());
        EXPECT_STREQ(String::FromFormat("Dialog %d option 2", d).GetCStr(), opts[2].Text.GetCStr());
        EXPECT_STREQ("weather", game.Dialogs[d].PropertyOverrides["Topic"].GetCStr());
    }
    EXPECT_EQ(2u, r_data.DataCounts.Dialogs);
    EXPECT_EQ((std::vector<uint32_t>{3u, 3u}), r_data.DataCounts.DialogOptions);
}

// An option that the save holds without DFLG_TEXTSET gets its definition's text, whatever the live option had; one with
// the flag gets the saved text
TEST_F(SavegameContent, DialogOptionWithoutItsOwnTextTakesTheDefinitions)
{
    Game &game = Game::Current();
    SetDialogs(1, 2);
    game.Dialogs[0].Options[1].Flags = DFLG_TEXTSET;
    game.Dialogs[0].Options[1].Text = "Saved text";
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Dialogs, saved, error)) << error;

    for (DialogOption &opt : game.Dialogs[0].Options)
    {
        opt.Flags = DFLG_TEXTSET;
        opt.Text = "Text of the live option";
    }
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Dialogs, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(0, game.Dialogs[0].Options[0].Flags);
    EXPECT_STREQ("Dialog 0 option 0", game.Dialogs[0].Options[0].Text.GetCStr());
    EXPECT_EQ(DFLG_TEXTSET, game.Dialogs[0].Options[1].Flags);
    EXPECT_STREQ("Saved text", game.Dialogs[0].Options[1].Text.GetCStr());
}

TEST_F(SavegameContent, SaveWithFewerDialogOptionsIsRefused)
{
    SetDialogs(1, 2);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Dialogs, saved, error)) << error;

    SetDialogs(1, 3);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Dialogs, r_data);
    ASSERT_FALSE(err);
    EXPECT_TRUE(HasErrorCode(err, kSvgErr_GameContentAssertion));
}

TEST_F(SavegameContent, MouseCursorsAreRestored)
{
    Game &game = Game::Current();
    // the cursor's script name is game data and not saved
    SetCursors(2);
    for (int i = 0; i < 2; ++i)
    {
        auto &cur = game.MouseCursors[i];
        cur.Sprite = 30 + i;
        cur.HotspotX = static_cast<short>(5 + i);
        cur.HotspotY = static_cast<short>(7 + i);
        cur.View = static_cast<short>(2 + i);
        cur.Flags = static_cast<uint8_t>(0x11 + i);
        cur.AnimationDelay = 9 + i;
    }
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Cursors, saved, error)) << error;

    SetCursors(2);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Cursors, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (int i = 0; i < 2; ++i)
    {
        const auto &cur = game.MouseCursors[i];
        EXPECT_EQ(30 + i, cur.Sprite);
        EXPECT_EQ(5 + i, cur.HotspotX);
        EXPECT_EQ(7 + i, cur.HotspotY);
        EXPECT_EQ(2 + i, cur.View);
        EXPECT_EQ(0x11 + i, cur.Flags);
        EXPECT_EQ(9 + i, cur.AnimationDelay);
    }
    EXPECT_EQ(2u, r_data.DataCounts.Cursors);
}

TEST_F(SavegameContent, AudioTypesAreRestored)
{
    Game &game = Game::Current();
    // the speech volume reduction, the crossfade speed and the default volume; the reserved channels are game data
    SetAudioTypes(2);
    for (int i = 0; i < 2; ++i)
    {
        game.AudioClipTypes[i].ReservedChannels = 1;
        game.AudioClipTypes[i].VolumeReductionWhileSpeechPlaying = 25 + i;
        game.AudioClipTypes[i].CrossfadeSpeed = 3 + i;
        game.Play.DefaultAudioTypeVolumes[i] = 60 + i;
    }
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Audio, saved, error)) << error;

    SetAudioTypes(2);
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_Audio, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (int i = 0; i < 2; ++i)
    {
        EXPECT_EQ(0, game.AudioClipTypes[i].ReservedChannels);
        EXPECT_EQ(25 + i, game.AudioClipTypes[i].VolumeReductionWhileSpeechPlaying);
        EXPECT_EQ(3 + i, game.AudioClipTypes[i].CrossfadeSpeed);
        EXPECT_EQ(60 + i, game.Play.DefaultAudioTypeVolumes[i]);
    }
    EXPECT_EQ(2u, r_data.DataCounts.AudioClipTypes);
}

TEST_F(SavegameContent, GameSetupIsRestored)
{
    Game &game = Game::Current();
    // every option, the player, the dialog bullet, the inventory cursor's hotspot marker and the default lip-sync frame
    for (int i = 0; i < GameDef::MAX_OPTIONS; ++i)
        game.Options[i] = 100 + i;
    game.Options[OPT_LIPSYNCTEXT] = 1;
    game.PlayerCharacterID = 2;
    game.DialogBulletSprite = 14;
    game.InventoryCursorHotspotColor = static_cast<int>(0xFF00FF80u);
    game.InventoryCursorHotspotCrossColor = 0x00123456;
    game.InventoryCursorHotspotSprite = 17;
    game.DefaultLipSyncFrame = 4;
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;

    GameSetupFields().Set();
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_GameState, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    // the restricted options keep the game's (RestoreLeavesTheRestrictedOptionsAsTheGameHasThem)
    for (int i = 0; i < GameDef::MAX_OPTIONS; ++i)
    {
        if (i != OPT_LIPSYNCTEXT)
            EXPECT_EQ(IsRestrictedOption(i) ? 0 : 100 + i, game.Options[i]) << "option " << i;
    }
    EXPECT_EQ(1, game.Options[OPT_LIPSYNCTEXT]);
    EXPECT_EQ(2, game.PlayerCharacterID);
    EXPECT_EQ(14, game.DialogBulletSprite);
    EXPECT_EQ(static_cast<int>(0xFF00FF80u), game.InventoryCursorHotspotColor);
    EXPECT_EQ(0x00123456, game.InventoryCursorHotspotCrossColor);
    EXPECT_EQ(17, game.InventoryCursorHotspotSprite);
    EXPECT_EQ(4, game.DefaultLipSyncFrame);
}

// The options that a script cannot set (GameDef::GetRestrictedOptions) keep the game's values whatever the save holds;
// the others come from the save, which holds every option (RestoredData::HasOptions)
TEST_F(SavegameContent, RestoreLeavesTheRestrictedOptionsAsTheGameHasThem)
{
    Game &game = Game::Current();
    int restricted_count = 0;
    int restricted_above_321 = 0;
    for (int i = 0; i < GameDef::MAX_OPTIONS; ++i)
    {
        game.Options[i] = 100 + i;
        restricted_count += IsRestrictedOption(i);
        restricted_above_321 += IsRestrictedOption(i) && i > OPT_HIGHESTOPTION_321;
    }
    ASSERT_LT(0, restricted_count);
    ASSERT_LT(0, restricted_above_321);
    const std::vector<uint8_t> saved = SaveGameState();

    for (int i = 0; i < GameDef::MAX_OPTIONS; ++i)
        game.Options[i] = 200 + i;
    RestoredData r_data;
    HSaveError err = Restore(saved, kSaveCmp_GameState, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_TRUE(r_data.HasOptions);
    for (int i = 0; i < GameDef::MAX_OPTIONS; ++i)
        EXPECT_EQ(IsRestrictedOption(i) ? 200 + i : 100 + i, game.Options[i]) << "option " << i;
}

// The script's game.no_multiloop_repeat, game.disable_antialiasing and game.disable_dialog_parser come back from a save
// with the number the script wrote: 0, 1 and other numbers (an int is behind each today, saved as it is)
TEST_F(SavegameContent, GameStateFlagsComeBackWithTheScriptsNumbers)
{
    Game &game = Game::Current();
    for (const auto &flag : kScriptFlags)
    {
        for (const int value : {0, 1, 5, -1})
        {
            SCOPED_TRACE(testing::Message() << flag.Name << " " << value);
            GameStaticManager.WriteInt32(&game.Play, flag.Offset, value);
            const std::vector<uint8_t> saved = SaveGameState();
            GameStaticManager.WriteInt32(&game.Play, flag.Offset, value == 0 ? 1 : 0);
            RestoreGameState(saved);
            EXPECT_EQ(value, GameStaticManager.ReadInt32(&game.Play, flag.Offset));
        }
    }
}

// The fields that the legacy layout held as bits of a word come back from a save in every combination, each a field of
// its own in the record: the mouse (input enabled, cursor shown), the voice speech (has a voice, blocking), always wait
// for the text. A blocking speech without a voice comes back as it was (the legacy reader made it a voice).
TEST_F(SavegameContent, GameStateBitsComeBackInEveryCombination)
{
    Game &game = Game::Current();
    struct Pair
    {
        bool First;
        bool Second;
    };
    const Pair cases[] = {{true, true}, {false, true}, {true, false}, {false, false}};
    for (const Pair &c : cases)
    {
        SCOPED_TRACE(testing::Message() << c.First << c.Second);
        game.Play.IsMouseInputEnabled = c.First;
        game.Play.IsMouseCursorShown = c.Second;
        game.Play.HasSpeechVoice = c.First;
        game.Play.IsSpeechVoiceBlocking = c.Second;
        game.Play.AlwaysWaitForSpeechText = c.First;
        const std::vector<uint8_t> saved = SaveGameState();
        game.Play.IsMouseInputEnabled = !c.First;
        game.Play.IsMouseCursorShown = !c.Second;
        game.Play.HasSpeechVoice = !c.First;
        game.Play.IsSpeechVoiceBlocking = !c.Second;
        game.Play.AlwaysWaitForSpeechText = !c.First;
        RestoreGameState(saved);
        EXPECT_EQ(c.First, game.Play.IsMouseInputEnabled);
        EXPECT_EQ(c.Second, game.Play.IsMouseCursorShown);
        EXPECT_EQ(c.First, game.Play.HasSpeechVoice);
        EXPECT_EQ(c.Second, game.Play.IsSpeechVoiceBlocking);
        EXPECT_EQ(c.First, game.Play.AlwaysWaitForSpeechText);
    }
    game.Play.HasSpeechVoice = false;
    game.Play.IsSpeechVoiceBlocking = false;
}

// The script timers come back from a save with their ticks left, a timer that has run out (1 tick: IsTimerExpired
// tells it once) included; a timer started after the save is gone, and one stopped after it runs again
TEST_F(SavegameContent, ScriptTimersComeBackFromASave)
{
    SetTimer(1, 40);
    SetTimer(1000, 7);
    SetTimer(0, 1);
    const std::vector<uint8_t> saved = SaveGameState();
    SetTimer(1, 0);
    SetTimer(1000, 3);
    SetTimer(5, 99);

    RestoreGameState(saved);
    EXPECT_EQ(40, GetTimerPos(1));
    EXPECT_EQ(7, GetTimerPos(1000));
    EXPECT_EQ(0, GetTimerPos(5));
    EXPECT_EQ(1, GetTimerPos(0));
    EXPECT_EQ(1, IsTimerExpired(0));
    EXPECT_EQ(0, IsTimerExpired(0));
    EXPECT_EQ(0, GetTimerPos(0));
}

// Start takes an ID that is not negative and a timeout above 0 and starts nothing else (the assertion is off in
// a Release build, where this runs)
#ifdef NDEBUG
TEST(ScriptTimersTest, StartRefusesANegativeIDAndATimeoutOfZero)
{
    ScriptTimerSet timers;
    timers.Start(-1, 5);
    timers.Start(3, 0);
    timers.Start(4, -2);
    EXPECT_TRUE(timers.Running().empty());
    EXPECT_EQ(0, timers.GetPos(-1));
    EXPECT_EQ(0, timers.GetPos(3));
    timers.Start(3, 5);
    timers.Start(3, 0);
    EXPECT_EQ(5, timers.GetPos(3));
}
#endif

TEST(ScriptTimersTest, ATimerCountsDownToOneAndStaysUntilItIsChecked)
{
    ScriptTimerSet timers;
    timers.Start(2, 3);
    EXPECT_EQ(3, timers.GetPos(2));
    timers.Update();
    EXPECT_EQ(2, timers.GetPos(2));
    EXPECT_FALSE(timers.Check(2));
    timers.Update();
    EXPECT_EQ(1, timers.GetPos(2));
    timers.Update();
    timers.Update();
    EXPECT_EQ(1, timers.GetPos(2));
    EXPECT_TRUE(timers.Check(2));
    EXPECT_EQ(0, timers.GetPos(2));
    EXPECT_FALSE(timers.Check(2));
    EXPECT_FALSE(timers.Check(7));
}

TEST(ScriptTimersTest, StopAndClearRemoveTimers)
{
    ScriptTimerSet timers;
    timers.Start(1, 4);
    timers.Start(2, 4);
    timers.Stop(1);
    timers.Stop(9);
    EXPECT_EQ(0, timers.GetPos(1));
    EXPECT_EQ(4, timers.GetPos(2));
    timers.Clear();
    EXPECT_TRUE(timers.Running().empty());
}

TEST(ScriptTimersTest, RestoreSkipsWhatStartWouldRefuse)
{
    ScriptTimerSet timers;
    timers.Restore(-5, 3);
    timers.Restore(5, 0);
    timers.Restore(6, -1);
    EXPECT_TRUE(timers.Running().empty());
    timers.Restore(0, 2);
    timers.Restore(0, 8);
    EXPECT_EQ(1u, timers.Running().size());
    EXPECT_EQ(8, timers.GetPos(0));
}

// A save and a restore give the same timers back
TEST_F(SavegameContent, ScriptTimersCountedDownComeBackAsTheyWere)
{
    Game &game = Game::Current();
    game.Play.ScriptTimers.Clear();
    game.Play.ScriptTimers.Start(3, 10);
    game.Play.ScriptTimers.Start(11, 2);
    game.Play.ScriptTimers.Start(500, 1);
    game.Play.ScriptTimers.Update();
    const std::vector<uint8_t> saved = SaveGameState();
    const ScriptTimerSet kept = game.Play.ScriptTimers;

    game.Play.ScriptTimers.Clear();
    game.Play.ScriptTimers.Start(8, 8);
    RestoreGameState(saved);
    EXPECT_EQ(kept.Running(), game.Play.ScriptTimers.Running());
    EXPECT_EQ(9, game.Play.ScriptTimers.GetPos(3));
    EXPECT_EQ(1, game.Play.ScriptTimers.GetPos(11));
    EXPECT_EQ(1, game.Play.ScriptTimers.GetPos(500));
    EXPECT_EQ(0, game.Play.ScriptTimers.GetPos(8));
    game.Play.ScriptTimers.Clear();
}

namespace
{

// Keeps the game state of the test process, and gives it back when it goes out of scope
struct KeptPlayState
{
    GameState Kept = std::move(Game::Current().Play);
    ~KeptPlayState() { Game::Current().Play = std::move(Kept); }
};

} // namespace

// Every field of the game state that is a part of the game's state comes back from a save, but the ones below. The rows
// of GameState say which fields those are, so a field added to it is checked here without a line of this test changing.
// The state is restored into a new one, as a started game has it (its default volumes one per audio type); the room's
// fields that the block also holds are the room's as it is, written and read back unchanged.
TEST_F(SavegameContent, EveryGameStateFieldIsRestored)
{
    // The saved fields that these blocks do not give back, and why
    const struct
    {
        const char *Name;
        const char *Reason;
    } not_restored_here[] = {
        {"GuiProperties", "saved by the \"GUI\" block, one per GUI; the test process has none"},
        {"GuiControlProperties", "saved by the \"GUI\" block, one per control; the test process has none"},
    };

    KeptPlayState kept;
    Game &game = Game::Current();
    GameState before = GameState();
    AlterFields(before);
    EXPECT_TRUE(FieldsAreDistinct(before));
    // the "Audio" block holds a default volume per audio type of the game
    SetAudioTypes(static_cast<int>(before.DefaultAudioTypeVolumes.size()));
    game.Play = GameState();
    AlterFields(game.Play);
    ASSERT_TRUE(DiffFields(before, game.Play).empty());
    const SaveCmpSelection blocks = static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_Audio);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(blocks, saved, error)) << error;

    game.Play = GameState();
    game.Play.DefaultAudioTypeVolumes.resize(game.AudioClipTypes.size());
    RestoredData r_data;
    HSaveError err = Restore(saved, blocks, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();

    std::string lost;
    std::vector<std::string> excluded;
    for (const String &line : DiffFields(before, game.Play, false))
    {
        const std::string text = line.GetCStr();
        const auto exclusion =
            std::find_if(std::begin(not_restored_here), std::end(not_restored_here),
                         [&text](const auto &field) { return text.rfind(std::string(field.Name) + ":", 0) == 0; });
        if (exclusion != std::end(not_restored_here))
            excluded.emplace_back(exclusion->Name);
        else
            lost += text + "\n";
    }
    EXPECT_EQ("", lost);
    // each exclusion is still needed: the field does not come back
    EXPECT_EQ(std::size(not_restored_here), excluded.size());
}

// A restore replaces the parsed words with the saved ones (a record replaces a list of plain values). The legacy reader
// adds the saved words to the ones the game has (GameState::ReadFromSavegame, std::back_inserter), which the restore
// does not meet: it reads into a new game, which has none.
TEST_F(SavegameContent, ParsedWordsAreReplacedByARestore)
{
    KeptPlayState kept;
    Game &game = Game::Current();
    game.Play = GameState();
    game.Play.ParsedWords = {5};
    const std::vector<uint8_t> saved = SaveGameState();
    game.Play.ParsedWords = {7, 8};

    RestoreGameState(saved);
    EXPECT_EQ((std::vector<uint16_t>{5}), game.Play.ParsedWords);
}

// The same state saved twice gives the same bytes, whatever order its maps and sets were filled in: the custom
// properties set during play, the inventory, the script timers and the do-once tokens are written in the order of
// their keys
TEST_F(SavegameContent, SameStateGivesTheSameBytesWhateverTheOrderOfItsMaps)
{
    Game &game = Game::Current();
    const char *const names[] = {"Mood", "Age", "Zest", "Colour", "Badge"};
    const int timers[] = {1000, 0, 5, 1};
    const SaveCmpSelection blocks =
        static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_Characters | kSaveCmp_InvItems);
    // fills the maps and sets in the order of the lists, or the other way round
    auto fill = [&](bool reversed)
    {
        SetCounts(1, 1);
        game.Play.DoOnceTokens.clear();
        for (int timer : timers)
            SetTimer(timer, 0);
        for (size_t n = 0; n < std::size(names); ++n)
        {
            const size_t i = reversed ? std::size(names) - 1 - n : n;
            game.Characters[0].PropertyOverrides[names[i]] = String::FromFormat("%zu", i);
            game.Characters[0].set_item_quantity(static_cast<int>(i * 7), static_cast<int>(i + 1));
            game.InventoryItems[0].PropertyOverrides[names[i]] = names[i];
            game.Play.DoOnceTokens.insert(names[i]);
        }
        for (size_t n = 0; n < std::size(timers); ++n)
        {
            const size_t i = reversed ? std::size(timers) - 1 - n : n;
            SetTimer(timers[i], 10 + static_cast<int>(i));
        }
    };
    std::vector<uint8_t> first, second;
    std::string error;
    fill(false);
    ASSERT_TRUE(Save(blocks, first, error)) << error;
    fill(true);
    ASSERT_TRUE(Save(blocks, second, error)) << error;
    EXPECT_EQ(first.size(), second.size());
    EXPECT_TRUE(first == second);
    game.Play.DoOnceTokens.clear();
}

TEST(SavegameState, AnimatedOverlayWaitIsRestored)
{
    // an overlay animation as AnimatedOverlay::WriteToSavegame writes it, 7 ticks before its next frame
    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        out.WriteInt32(3); // overlay id
        out.WriteInt32(kAnimOver_PauseWithGame);
        out.WriteInt16(2); // view
        out.WriteInt16(1); // loop
        out.WriteInt16(4); // frame
        out.WriteInt8(kAnimFlow_Repeat);
        out.WriteInt8(kAnimDirForward);
        out.WriteInt8(kAnimDirBackward);
        out.WriteInt8(0);
        out.WriteInt16(5); // delay
        out.WriteInt16(7); // wait
        out.WriteInt8(60); // audio volume
        out.WriteInt8(0);
        out.WriteInt8(0);
        out.WriteInt8(0);
    }

    AnimatedOverlay over;
    {
        Stream in(std::make_unique<VectorStream>(saved));
        over.ReadFromSavegame(&in, kAnimOverSvgVersion_40024);
    }
    EXPECT_EQ(3, over.GetOverID());
    EXPECT_EQ(2, over.GetView());
    EXPECT_EQ(1, over.GetLoop());
    EXPECT_EQ(4, over.GetFrame());
    // the wait counter has no getter: the restored overlay must write back the same bytes
    std::vector<uint8_t> again;
    {
        Stream out(std::make_unique<VectorStream>(again, kStream_Write));
        over.WriteToSavegame(&out);
    }
    EXPECT_TRUE(saved == again);
}

TEST(SavegameState, RoomStatusReadsTheCountsInTheWrittenOrder)
{
    // a room state as RoomState::WriteToSavegame lays it out, with a walk-area count (1) that differs from
    // the walk-behind count (2), so that reading the two counts swapped misplaces the data after them
    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        out.WriteInt8(1);    // IsVisited
        out.WriteInt32(0);   // objects
        out.WriteInt32(0);   // hotspots
        out.WriteInt32(0);   // regions
        out.WriteInt32(1);   // walk areas
        out.WriteInt32(2);   // walk-behinds
        out.WriteInt32(111); // walk-behind baselines
        out.WriteInt32(222);
        out.WriteInt32(0); // the walk area: 3 reserved values
        out.WriteInt32(0);
        out.WriteInt32(0);
        out.WriteFloat32(0.5f);                      // its face direction ratio
        Properties::WriteValues(StringIMap(), &out); // room properties
        out.WriteInt32(0);                           // script data size
        out.WriteInt32(kRoomStatSvgVersion_Current); // content format
        out.WriteInt32(0);
        out.WriteInt32(0);
        out.WriteInt32(0);
        out.WriteFloat32(0.25f); // face direction ratio
        out.WriteInt32(0);       // background shader id
        out.WriteInt32(0);       // background shader handle
        out.WriteInt32(0);
        Properties::WriteValues(StringIMap(), &out); // the walk area's properties
    }

    RoomState room;
    Stream in(std::make_unique<VectorStream>(saved));
    room.ReadFromSavegame(&in, kRoomStatSvgVersion_Current);
    EXPECT_EQ(1, room.IsVisited);
    EXPECT_EQ(111, room.WalkBehinds[0].Baseline);
    EXPECT_EQ(222, room.WalkBehinds[1].Baseline);
    EXPECT_EQ(0.5f, room.WalkAreas[0].FaceDirectionRatio);
    EXPECT_EQ(0.25f, room.FaceDirectionRatio);
    EXPECT_EQ(static_cast<soff_t>(saved.size()), in.GetPosition());
}
