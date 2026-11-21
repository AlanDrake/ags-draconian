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
// Savegame round trip (issue #2814): the game state is set up, written as a
// save (the blocks, SavegameBlocks), then the state is cleared and restored
// from the save, and written once more. The two saves must be the same bytes,
// and the restored state must be what was saved.
//
// The tests run in the process without a loaded game, so they work with the
// state that exists at start: the engine's global objects with their defaults.
// The script blocks are left out, because they need the game's scripts.
// The blocks' framing refuses what is not a whole block of a known name; the
// script names of an entity list are read within its block, and a list of a
// save of revision 1 holds none. The legacy reader refuses a component of a version older than the first 4.0
// save format. The saved schema is held by a snapshot (save_schema.txt).
//
//=============================================================================
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "game/customproperties.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/save/savegame.h"
#include "game/save/savegame_blocks.h"
#include "game/save/savegame_components.h"
#include "game/save/savegame_internal.h"
#include "game/world/character.h"
#include "gtest/gtest.h"
#include "util/field_record.h"
#include "util/field_table.h"
#include "util/memorystream.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// Blocks that can be saved and restored without a game loaded (see above)
struct ComponentInfo
{
    const char *Name;
    SaveCmpSelection Selection;
};

const ComponentInfo kComponents[] = {
    {"GameState", kSaveCmp_GameState},
    {"Audio", kSaveCmp_Audio},
    {"Characters", kSaveCmp_Characters},
    {"Dialogs", kSaveCmp_Dialogs},
    {"GUI", kSaveCmp_GUI},
    {"InvItems", kSaveCmp_InvItems},
    {"Cursors", kSaveCmp_Cursors},
    {"Views", kSaveCmp_Views},
    {"DynamicSprites", kSaveCmp_DynamicSprites},
    {"Overlays", kSaveCmp_Overlays},
    {"Rooms", kSaveCmp_Rooms},
    {"ThisRoom", kSaveCmp_ThisRoom},
    {"Plugins", kSaveCmp_Plugins},
    {"ObjectSprites", kSaveCmp_ObjectSprites},
};

const SaveCmpSelection kAllWorkingComponents = static_cast<SaveCmpSelection>(kSaveCmp_All & ~kSaveCmp_Scripts);

// Writes the blocks to a buffer
bool Save(SaveCmpSelection cmp, bool compress, std::vector<uint8_t> &buf, std::string &error)
{
    // the dynamic sprites block reads the sprite table through the sprite cache, as the engine has it
    init_sprite_cache();
    buf.clear();
    Stream out(std::make_unique<VectorStream>(buf, kStream_Write));
    HSaveError err = SavegameBlocks::WriteAll(&out, cmp, compress, 0u, nullptr);
    if (!err)
        error = err->FullMessage().GetCStr();
    return static_cast<bool>(err);
}

// Restores the blocks from a buffer
HSaveError RestoreBlocks(const std::vector<uint8_t> &buf, SaveCmpSelection cmp)
{
    init_sprite_cache();
    Stream in(std::make_unique<VectorStream>(buf));
    PreservedParams pp;
    RestoredData r_data;
    return SavegameBlocks::ReadAll(&in, kSaveRev_Current, cmp, pp, r_data);
}

bool Restore(const std::vector<uint8_t> &buf, SaveCmpSelection cmp, std::string &error)
{
    HSaveError err = RestoreBlocks(buf, cmp);
    if (!err)
        error = err->FullMessage().GetCStr();
    return static_cast<bool>(err);
}

// Tells whether the error, or one that caused it, has this code (a block's error is wrapped in the list's)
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

void AppendText(std::vector<uint8_t> &buf, const std::string &text)
{
    buf.insert(buf.end(), text.begin(), text.end());
}

void AppendInt32(std::vector<uint8_t> &buf, int32_t value)
{
    for (int i = 0; i < 4; ++i)
        buf.push_back(static_cast<uint8_t>(value >> (i * 8)));
}

// A list of blocks with one block of that name and its data, not deflated; data_size is the size its header gives
std::vector<uint8_t> MakeBlockList(const char *name, const std::vector<uint8_t> &data, int32_t data_size)
{
    std::vector<uint8_t> buf;
    AppendText(buf, "<Blocks>");
    AppendText(buf, std::string("<") + name + ">");
    AppendInt32(buf, 4 * sizeof(int32_t)); // header size
    AppendInt32(buf, 0);                   // flags
    AppendInt32(buf, data_size);
    AppendInt32(buf, data_size); // inflated size
    buf.insert(buf.end(), data.begin(), data.end());
    AppendText(buf, std::string("</") + name + ">");
    AppendText(buf, "</Blocks>");
    return buf;
}

// The data of the block of that name in a list of blocks (after its header of four int32); empty if there is none
std::vector<uint8_t> BlockData(const std::vector<uint8_t> &save, const std::string &name)
{
    const std::string tag = "<" + name + ">";
    const auto at = std::search(save.begin(), save.end(), tag.begin(), tag.end());
    if (at == save.end())
        return {};
    Stream in(std::make_unique<VectorStream>(save));
    in.Seek(static_cast<soff_t>(at - save.begin() + tag.size()), kSeekBegin);
    const int32_t header_size = in.ReadInt32();
    in.ReadInt32(); // flags
    const int32_t data_size = in.ReadInt32();
    const size_t data_pos = static_cast<size_t>(at - save.begin()) + tag.size() + header_size;
    if (data_size < 0 || data_pos + data_size > save.size())
        return {};
    return std::vector<uint8_t>(save.begin() + data_pos, save.begin() + data_pos + data_size);
}

// A component list of the legacy format with one component of that name and format version, and its data
std::vector<uint8_t> MakeComponentList(const char *name, int32_t version, const std::vector<uint8_t> &data = {})
{
    std::vector<uint8_t> buf;
    AppendText(buf, "<Components>");
    AppendText(buf, std::string("<") + name + ">");
    AppendInt32(buf, 6 * sizeof(int32_t)); // header size
    AppendInt32(buf, 0);                   // flags
    AppendInt32(buf, version);
    AppendInt32(buf, static_cast<int32_t>(data.size())); // data size
    AppendInt32(buf, static_cast<int32_t>(data.size())); // uncompressed size
    AppendInt32(buf, 0);                                 // checksum
    buf.insert(buf.end(), data.begin(), data.end());
    AppendText(buf, std::string("</") + name + ">");
    AppendText(buf, "</Components>");
    return buf;
}

// The game's characters, for a test: count characters in their default state, the game's list emptied again at the end
struct TestCharacters
{
    explicit TestCharacters(int count) { Reset(count); }
    // Emptying the list allocates nothing
    // NOLINTNEXTLINE(bugprone-exception-escape)
    ~TestCharacters() { Reset(0); }
    static void Reset(int count)
    {
        Game &game = Game::Current();
        game.Characters.clear();
        game.Characters.resize(count);
        game.MutableDef().CharacterCount = count;
    }
};

// The position of a record type in a schema, by which a record set names it (savegame_blocks.cpp)
int64_t TypeIndex(const RecordSchema &schema, const char *name)
{
    for (size_t i = 0; i < schema.GetCount(); ++i)
    {
        if (schema.GetType(i).Name == name)
            return static_cast<int64_t>(i);
    }
    return -1;
}

// The script name of character i in the game's definition, which a restore checks a save's name against; empty past the
// definition's list (TestCharacters sets the count, not the list)
String CharacterScriptName(size_t i)
{
    const GameDef &game_def = Game::Current().Def();
    return i < game_def.Characters.size() ? game_def.Characters[i].ScriptName : String();
}

// The data of a "Characters" block written by hand (savegame_blocks.cpp): the list's length, the script name of each
// object of the list (the game's, CharacterScriptName), the schema, the count of the objects, each object as its index
// and the record set that write_set writes for it
std::vector<uint8_t> CharactersBlockData(int64_t length, const RecordSchema &schema, const std::vector<size_t> &indices,
                                         const std::function<void(RecordOutput &, size_t)> &write_set)
{
    std::vector<uint8_t> data;
    {
        Stream out(std::make_unique<VectorStream>(data, kStream_Write));
        RecordOutput rec(&out);
        rec.WriteInt(length);
        for (int64_t i = 0; i < length; ++i)
            rec.WriteString(CharacterScriptName(static_cast<size_t>(i)));
        schema.Write(&out);
        rec.WriteCount(indices.size());
        for (size_t index : indices)
        {
            rec.WriteInt(static_cast<int64_t>(index));
            write_set(rec, index);
        }
    }
    return data;
}

// Writes a character's two records, as the engine writes them (a record set of CharacterDef and CharacterState)
void WriteCharacterSet(const Character &ch, const RecordSchema &schema, RecordOutput &rec)
{
    rec.WriteCount(2);
    rec.WriteInt(TypeIndex(schema, "CharacterDef"));
    WriteRecord<CharacterDef>(ch, rec);
    rec.WriteInt(TypeIndex(schema, "CharacterState"));
    WriteRecord<CharacterState>(ch, rec);
}

// Restores a list of blocks with the restore's flags
HSaveError RestoreBlocks(const std::vector<uint8_t> &buf, SaveCmpSelection cmp, RestoredData &r_data)
{
    Stream in(std::make_unique<VectorStream>(buf));
    PreservedParams pp;
    return SavegameBlocks::ReadAll(&in, kSaveRev_Current, cmp, pp, r_data);
}

// The fields in which two characters differ, by their tables, without the derived ones
std::string CharacterDiff(const Character &a, const Character &b)
{
    std::string lines;
    for (const String &line : DiffFields<CharacterDef>(a, b, false))
        lines += std::string(line.GetCStr()) + "\n";
    for (const String &line : DiffFields<CharacterState>(a, b, false))
        lines += std::string(line.GetCStr()) + "\n";
    return lines;
}

// The data of a "Characters" component of the legacy format at its last version (kCharSvgVersion_Current), for one
// character in its default state, laid out as the legacy reader reads it (ReadCharacterDef, Character::ReadFromSavegame,
// Properties::ReadValues); process_idle_at takes the position of the "process idle this time" byte
std::vector<uint8_t> LegacyCharacterData(size_t &process_idle_at)
{
    std::vector<uint8_t> data;
    {
        Stream out(std::make_unique<VectorStream>(data, kStream_Write));
        auto int32s = [&out](int count) { out.WriteByteCount(0, count * sizeof(int32_t)); };
        auto int16s = [&out](int count) { out.WriteByteCount(0, count * sizeof(int16_t)); };
        auto int8s = [&out](int count) { out.WriteByteCount(0, count); };
        out.WriteInt32(1); // characters
        // ReadCharacterDef
        int32s(9); // NormalView ... Flags
        int16s(2); // legacy following
        int32s(1); // IdleView
        int16s(4); // IdleDelay, IdleTimeLeft, Opacity, Baseline
        int32s(3); // ActiveInventory, SpeechColor, ThinkView
        int16s(6); // BlinkView, BlinkInterval, BlinkTimer, BlinkFrame, WalkSpeedY, legacy view offset
        int32s(2); // Z, WalkWait
        int16s(4); // SpeechAnimationDelay, IdleAnimationDelay, BlockingWidth, BlockingHeight
        int32s(1); // ID
        int16s(8); // legacy view offset, WalkWaitCounter, Loop, Frame, MoveListID, legacy animating, WalkSpeedX, delay
        int32s(1); // inventory quantities: none
        int16s(2); // legacy action position
        int32s(1); // the name: empty
        int8s(1);  // legacy enabled and visible
        int16s(2); // BlockingX, BlockingY
        // Character::ReadFromSavegame
        int32s(1);  // inventory: none
        int16s(10); // Width ... TintLight
        process_idle_at = static_cast<size_t>(out.GetPosition());
        int8s(1);  // ProcessIdleThisTime
        int8s(1);  // SlowMoveCounter
        int16s(1); // WalkAnimWait
        int8s(4);  // AnimationVolume, the animation's volume, AudioPanning, reserved
        int32s(3); // Following, FollowDistance, FollowEagerness
        int32s(4); // AudioSpeed, reserved
        int32s(8); // BlendMode, colour flags, transform
        int32s(5); // Rotation, the pivot and the anchor (floats)
        int32s(4); // FaceDirectionRatio, MoveListHandle, RuntimeFlags, Turns
        int32s(2); // ShaderID, ShaderHandle
        int8s(4);  // the animation's flow and directions, reserved
        int16s(2); // the animation's delay, reserved
        int32s(6); // GraphicOffset, ViewAnchor (floats), ViewOffset
        int32s(2); // PivotOffset
        Properties::WriteValues(StringIMap(), &out);
    }
    return data;
}

// The script timer that SetPlayState starts, and its ticks left
const int kTimerId = 3;
const int kTimerTicks = 40;

// Some of the state that the game state component saves, with values that no new game has: among them the three
// script variables that are flags (game.no_multiloop_repeat, game.disable_antialiasing, game.disable_dialog_parser), the
// fields that the save holds as bits of a word, and a script timer
void SetPlayState()
{
    Game &game = Game::Current();
    game.Play.NoMultiLoopRepeat = 1;
    game.Play.DisableAntialiasing = 1;
    game.Play.DisableDialogParser = 1;
    game.Play.IsMouseInputEnabled = false;
    game.Play.IsMouseCursorShown = false;
    game.Play.AlwaysWaitForSpeechText = true;
    game.Play.HasSpeechVoice = true;
    game.Play.IsSpeechVoiceBlocking = true;
    SetTimer(kTimerId, kTimerTicks);
    game.Play.UsedMode = 7;
    game.Play.MessageTimeLeft = 321;
    game.Play.UsedInventory = 4;
    game.Play.TextReadingSpeed = 17;
    game.Play.GlobalSpeechAnimationDelay = 5;
    game.Play.TextShadowColor = 12;
    game.Play.FastForward = 1;
    game.Play.LipSyncSpeed = 6;
    game.Play.SpeechAnimationStopTimeMargin = 13;
    game.Play.TextReadingSpeedModifier = -3;
    game.Play.GameSpeedModifier = 25;
    game.Play.SpeechBubbleWidth = 99;
    game.Play.DialogOptionsPaddingX = 8;
    game.Play.TopBarBackColor = 31;
    game.Play.TopBarFont = 2;
    game.Play.BackgroundSpeechGameSpeed = 1;
}

// The state that SetPlayState sets, as a new game has it
void ClearPlayState()
{
    Game &game = Game::Current();
    game.Play.NoMultiLoopRepeat = 0;
    game.Play.DisableAntialiasing = 0;
    game.Play.DisableDialogParser = 0;
    game.Play.IsMouseInputEnabled = true;
    game.Play.IsMouseCursorShown = true;
    game.Play.AlwaysWaitForSpeechText = false;
    game.Play.HasSpeechVoice = false;
    game.Play.IsSpeechVoiceBlocking = false;
    SetTimer(kTimerId, 0);
    game.Play.UsedMode = 0;
    game.Play.MessageTimeLeft = 0;
    game.Play.UsedInventory = 0;
    game.Play.TextReadingSpeed = 0;
    game.Play.GlobalSpeechAnimationDelay = 0;
    game.Play.TextShadowColor = 0;
    game.Play.FastForward = 0;
    game.Play.LipSyncSpeed = 0;
    game.Play.SpeechAnimationStopTimeMargin = 0;
    game.Play.TextReadingSpeedModifier = 0;
    game.Play.GameSpeedModifier = 0;
    game.Play.SpeechBubbleWidth = 0;
    game.Play.DialogOptionsPaddingX = 0;
    game.Play.TopBarBackColor = 0;
    game.Play.TopBarFont = 0;
    game.Play.BackgroundSpeechGameSpeed = 0;
}

void ExpectPlayState()
{
    Game &game = Game::Current();
    EXPECT_EQ(1, game.Play.NoMultiLoopRepeat);
    EXPECT_EQ(1, game.Play.DisableAntialiasing);
    EXPECT_EQ(1, game.Play.DisableDialogParser);
    EXPECT_FALSE(game.Play.IsMouseInputEnabled);
    EXPECT_FALSE(game.Play.IsMouseCursorShown);
    EXPECT_TRUE(game.Play.AlwaysWaitForSpeechText);
    EXPECT_TRUE(game.Play.HasSpeechVoice);
    EXPECT_TRUE(game.Play.IsSpeechVoiceBlocking);
    EXPECT_EQ(kTimerTicks, GetTimerPos(kTimerId));
    EXPECT_EQ(7, game.Play.UsedMode);
    EXPECT_EQ(321, game.Play.MessageTimeLeft);
    EXPECT_EQ(4, game.Play.UsedInventory);
    EXPECT_EQ(17, game.Play.TextReadingSpeed);
    EXPECT_EQ(5, game.Play.GlobalSpeechAnimationDelay);
    EXPECT_EQ(12, game.Play.TextShadowColor);
    EXPECT_EQ(1, game.Play.FastForward);
    EXPECT_EQ(6, game.Play.LipSyncSpeed);
    EXPECT_EQ(13, game.Play.SpeechAnimationStopTimeMargin);
    EXPECT_EQ(-3, game.Play.TextReadingSpeedModifier);
    EXPECT_EQ(25, game.Play.GameSpeedModifier);
    EXPECT_EQ(99, game.Play.SpeechBubbleWidth);
    EXPECT_EQ(8, game.Play.DialogOptionsPaddingX);
    EXPECT_EQ(31, game.Play.TopBarBackColor);
    EXPECT_EQ(2, game.Play.TopBarFont);
    EXPECT_EQ(1, game.Play.BackgroundSpeechGameSpeed);
}

} // namespace

TEST(Savegame, RestoredStateIsWhatWasSaved)
{
    SetPlayState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, false, saved, error)) << error;

    ClearPlayState();
    ASSERT_TRUE(Restore(saved, kSaveCmp_GameState, error)) << error;
    ExpectPlayState();
    ClearPlayState();
}

TEST(Savegame, SaveRestoreSaveGivesTheSameBytes)
{
    SetPlayState();
    std::vector<uint8_t> first, second;
    std::string error;
    ASSERT_TRUE(Save(kAllWorkingComponents, false, first, error)) << error;

    ClearPlayState();
    ASSERT_TRUE(Restore(first, kAllWorkingComponents, error)) << error;
    ASSERT_TRUE(Save(kAllWorkingComponents, false, second, error)) << error;
    ClearPlayState();
    EXPECT_EQ(first.size(), second.size());
    EXPECT_TRUE(first == second);
}

TEST(Savegame, EveryComponentSavesAndRestoresTheSameBytes)
{
    const size_t count = sizeof(kComponents) / sizeof(kComponents[0]);
    for (size_t i = 0; i < count; ++i)
    {
        std::vector<uint8_t> first, second;
        std::string error;
        ASSERT_TRUE(Save(kComponents[i].Selection, false, first, error)) << kComponents[i].Name << ": " << error;
        EXPECT_FALSE(first.empty()) << kComponents[i].Name;
        ASSERT_TRUE(Restore(first, kComponents[i].Selection, error)) << kComponents[i].Name << ": " << error;
        ASSERT_TRUE(Save(kComponents[i].Selection, false, second, error)) << kComponents[i].Name << ": " << error;
        EXPECT_TRUE(first == second) << kComponents[i].Name;
    }
}

TEST(Savegame, CompressedSaveRestoresTheSameStateAsPlain)
{
    SetPlayState();
    std::vector<uint8_t> plain, compressed, again;
    std::string error;
    ASSERT_TRUE(Save(kAllWorkingComponents, false, plain, error)) << error;
    ASSERT_TRUE(Save(kAllWorkingComponents, true, compressed, error)) << error;
    EXPECT_LT(compressed.size(), plain.size());

    ClearPlayState();
    ASSERT_TRUE(Restore(compressed, kAllWorkingComponents, error)) << error;
    ExpectPlayState();
    // saving the state restored from the compressed save gives the plain save back
    ASSERT_TRUE(Save(kAllWorkingComponents, false, again, error)) << error;
    EXPECT_TRUE(plain == again);
    ClearPlayState();
}

TEST(Savegame, SaveWithNoComponentsIsJustTheList)
{
    std::vector<uint8_t> buf;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_None, false, buf, error)) << error;
    // the opening and closing tags of the list of blocks, and nothing between
    EXPECT_GT(buf.size(), 0u);
    EXPECT_LT(buf.size(), 200u);
    ASSERT_TRUE(Restore(buf, kSaveCmp_None, error)) << error;
}

// The legacy reader (SavegameComponents::ReadAll) refuses a component older than the first 4.0 save format
TEST(Savegame, ComponentOlderThan400IsRefused)
{
    // the lowest version of every component whose 4.0 format has one above 0
    const struct
    {
        const char *Name;
        int32_t Lowest;
    } floors[] = {
        {"Game State", 4000000},        {"Audio", 2},
        {"Characters", 4000000},        {"GUI", 4000000},
        {"Mouse Cursors", 1},           {"Overlays", 4000000},
        {"AnimatedOverlays", 4000024},  {"Room States", 4000003},
        {"Loaded Room State", 4000003}, {"Move Lists", 4000000},
        {"Managed Pool", 4000000},      {"RTTI", 4000000},
    };
    for (const auto &floor : floors)
    {
        const std::vector<uint8_t> buf = MakeComponentList(floor.Name, floor.Lowest - 1);
        Stream in(std::make_unique<VectorStream>(buf));
        PreservedParams pp;
        RestoredData r_data;
        HSaveError err = SavegameComponents::ReadAll(&in, kSvgVersion_Current, kSaveCmp_All, pp, r_data);
        ASSERT_FALSE(err) << floor.Name;
        // the component's error is wrapped in the list's
        bool version_refused = err->Code() == kSvgErr_UnsupportedComponentVersion;
        for (PError cause = err->PreviousError(); cause; cause = cause->PreviousError())
        {
            version_refused |= cause->Code() == kSvgErr_UnsupportedComponentVersion;
        }
        EXPECT_TRUE(version_refused) << floor.Name << ": " << err->FullMessage().GetCStr();
        const std::string expected = String::FromFormat("supported: %d - ", floor.Lowest).GetCStr();
        EXPECT_NE(std::string::npos, std::string(err->FullMessage().GetCStr()).find(expected))
            << floor.Name << ": " << err->FullMessage().GetCStr();
    }
}

TEST(Savegame, TruncatedSaveIsRefused)
{
    SetPlayState();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, false, saved, error)) << error;
    ClearPlayState();

    const size_t cuts[] = {saved.size() / 2, saved.size() - 1, 20};
    for (size_t i = 0; i < sizeof(cuts) / sizeof(cuts[0]); ++i)
    {
        std::vector<uint8_t> cut(saved.begin(), saved.begin() + cuts[i]);
        EXPECT_FALSE(Restore(cut, kSaveCmp_GameState, error)) << "cut at " << cuts[i] << " of " << saved.size();
    }
}

TEST(Savegame, UnknownBlockIsRefused)
{
    const std::vector<uint8_t> buf = MakeBlockList("No Such Block", {}, 0);
    HSaveError err = RestoreBlocks(buf, kSaveCmp_All);
    ASSERT_FALSE(err);
    EXPECT_TRUE(HasErrorCode(err, kSvgErr_UnsupportedComponent)) << err->FullMessage().GetCStr();
    // also when the selection takes no block: a name that the engine does not know is not skipped
    err = RestoreBlocks(buf, kSaveCmp_None);
    ASSERT_FALSE(err);
    EXPECT_TRUE(HasErrorCode(err, kSvgErr_UnsupportedComponent)) << err->FullMessage().GetCStr();
}

// A block that the selection leaves out is read past by the size its header gives, whatever its data
TEST(Savegame, BlockLeftOutOfTheSelectionIsSkippedBySize)
{
    const std::vector<uint8_t> data = {0xFF, 0xFE, 0xFD, 0xFC, 0xFB};
    const std::vector<uint8_t> buf = MakeBlockList("Game Info", data, static_cast<int32_t>(data.size()));
    std::string error;
    EXPECT_TRUE(Restore(buf, kSaveCmp_None, error)) << error;
    EXPECT_FALSE(Restore(buf, kSaveCmp_GameState, error));
}

// A block whose header gives more data than the save holds is refused before anything of that size is made
TEST(Savegame, TruncatedBlockIsRefused)
{
    const std::vector<uint8_t> data(10, 0);
    for (int32_t size : {1000, 0x7FFFFFFF})
    {
        HSaveError err = RestoreBlocks(MakeBlockList("Game Info", data, size), kSaveCmp_All);
        ASSERT_FALSE(err) << size;
        EXPECT_TRUE(HasErrorCode(err, kSvgErr_ComponentSizeMismatch)) << err->FullMessage().GetCStr();
    }
}

// A block whose records end before its layout does is refused (RecordInput fails), as is one whose schema is cut
TEST(Savegame, BlockWhoseRecordsEndEarlyIsRefused)
{
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, false, saved, error)) << error;
    const std::vector<uint8_t> data = BlockData(saved, "Game State");
    ASSERT_GT(data.size(), 10u);
    for (size_t size : {data.size() - 1, data.size() / 2, size_t(3)})
    {
        const std::vector<uint8_t> cut(data.begin(), data.begin() + size);
        HSaveError err = RestoreBlocks(MakeBlockList("Game State", cut, static_cast<int32_t>(size)), kSaveCmp_All);
        ASSERT_FALSE(err) << size;
        EXPECT_TRUE(HasErrorCode(err, kSvgErr_InconsistentData)) << size << ": " << err->FullMessage().GetCStr();
    }
}

// A list of components of the legacy format is not a list of blocks
TEST(Savegame, ComponentListIsNotABlockList)
{
    HSaveError err = RestoreBlocks(MakeComponentList("Game Info", 0), kSaveCmp_All);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_ComponentListOpeningTagFormat, err->Code());
}

//-----------------------------------------------------------------------------
//
// The saved schema: Engine/test/data/save_schema.txt holds "revision N" and the printed schema of every block of
// records, in block order, as kSaveRev_Current N has it. To change what a save holds: raise kSaveRev_Current by one
// (savegame.h), then regenerate the snapshot and review the diff:
//   AGS_UPDATE_SNAPSHOTS=1 engine_full_test --gtest_filter='SaveSchema.*'
// The regeneration refuses to write while the fields differ and the revision is the snapshot's.
//
//-----------------------------------------------------------------------------

namespace
{

// The saved fields: "[<block>]" and the block's schema printed (RecordSchema::Print), for each block of records
std::string SavedFieldsText()
{
    std::string text;
    for (const SavegameBlocks::BlockSchema &block : SavegameBlocks::DescribeBlocks())
    {
        text += std::string("[") + block.Name.GetCStr() + "]\n";
        text += block.Schema.Print().GetCStr();
    }
    return text;
}

std::string ReadTextFile(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    // the snapshot may have been checked out with CRLF line endings
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}

// The lines of the saved fields, each with its block and type in front ("[Game State] GameState    UsedMode: Int"),
// sorted, for a diff that says where a line belongs
std::vector<std::string> FieldLines(const std::string &text)
{
    std::vector<std::string> lines;
    std::istringstream ss(text);
    std::string block, type;
    for (std::string line; std::getline(ss, line);)
    {
        if (line.empty())
            continue;
        if (line[0] == '[')
            block = line;
        else if (line[0] != ' ')
            type = line;
        lines.push_back(block + " " + (line[0] == ' ' ? type : std::string()) + line);
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

// One record type, printed as a schema prints it
std::string TypeText(const RecordType &type)
{
    RecordSchema one;
    one.Add(type.Name).Fields = type.Fields;
    return one.Print().GetCStr();
}

} // namespace

TEST(SaveSchema, MatchesTheSnapshot)
{
    const std::string path = SAVE_SCHEMA_SNAPSHOT;
    const std::string fields = SavedFieldsText();
    ASSERT_FALSE(fields.empty());
    const std::string snapshot = ReadTextFile(path);
    int snapshot_revision = -1;
    std::string snapshot_fields;
    const size_t first_end = snapshot.find('\n');
    if (snapshot.compare(0, 9, "revision ") == 0 && first_end != std::string::npos)
    {
        snapshot_revision = std::atoi(snapshot.substr(9, first_end - 9).c_str());
        snapshot_fields = snapshot.substr(first_end + 1);
    }
    const bool fields_changed = fields != snapshot_fields;
    const bool revision_changed = snapshot_revision != static_cast<int>(kSaveRev_Current);
    const std::string regenerate =
        "AGS_UPDATE_SNAPSHOTS=1 engine_full_test --gtest_filter='SaveSchema.*' (then review the diff)";

    if (fields_changed && !revision_changed)
    {
        const std::vector<std::string> expected = FieldLines(snapshot_fields);
        const std::vector<std::string> actual = FieldLines(fields);
        std::vector<std::string> removed, added;
        std::set_difference(expected.begin(), expected.end(), actual.begin(), actual.end(),
                            std::back_inserter(removed));
        std::set_difference(actual.begin(), actual.end(), expected.begin(), expected.end(), std::back_inserter(added));
        std::string report = "What a save holds differs from " + path + ", which was taken at kSaveRev_Current (" +
                             std::to_string(static_cast<int>(kSaveRev_Current)) +
                             "). Raise kSaveRev_Current by one in Engine/game/save/savegame.h, with a line saying "
                             "what changed, then regenerate the snapshot: " +
                             regenerate + "\n";
        for (const std::string &line : removed)
            report += "  - " + line + "\n";
        for (const std::string &line : added)
            report += "  + " + line + "\n";
        FAIL() << report;
    }

    if (std::getenv("AGS_UPDATE_SNAPSHOTS"))
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(out.good()) << "cannot write " << path;
        out << "revision " << static_cast<int>(kSaveRev_Current) << "\n" << fields;
        return;
    }

    ASSERT_FALSE(snapshot.empty()) << "missing snapshot " << path << "; make it with " << regenerate;
    EXPECT_FALSE(revision_changed) << "kSaveRev_Current is " << static_cast<int>(kSaveRev_Current) << ", and " << path
                                   << " was taken at revision " << snapshot_revision
                                   << ": the file is stale, regenerate it: " << regenerate;
}

// Every saved field of every block has a stored form (a point in time has none: FirstUnstorableField)
TEST(SaveSchema, EveryFieldCanBeStored)
{
    for (const SavegameBlocks::BlockSchema &block : SavegameBlocks::DescribeBlocks())
    {
        EXPECT_EQ("", std::string(FirstUnstorableField(block.Schema).GetCStr())) << block.Name.GetCStr();
        EXPECT_FALSE(block.Parts.empty()) << block.Name.GetCStr();
    }
}

// No two tables that the blocks store have the same name: a name is a record type of the save, and a schema holds a
// type of a name once (AddRecordType takes the type it has). A struct that a block stores (its part's first type) is
// told apart by its table; a type that a struct holds inside it has one description wherever it is.
TEST(SaveSchema, NoTwoTablesShareAName)
{
    std::map<std::string, const void *> stored;      // the structs that the blocks store, by their table
    std::map<std::string, std::string> stored_texts; // and their description, the first one found
    std::map<std::string, std::string> nested;       // the types inside them, by their description
    for (const SavegameBlocks::BlockSchema &block : SavegameBlocks::DescribeBlocks())
    {
        SCOPED_TRACE(block.Name.GetCStr());
        for (const SavegameBlocks::BlockSchema::Part &part : block.Parts)
        {
            ASSERT_GT(part.Schema.GetCount(), 0u);
            const RecordType &first = part.Schema.GetType(0);
            const std::string name = first.Name.GetCStr();
            const auto in_stored = stored.emplace(name, part.Table);
            EXPECT_EQ(in_stored.first->second, part.Table) << "two tables are named " << name;
            stored_texts.emplace(name, TypeText(first));
            // the block's schema has the type as the part describes it, not another type of that name
            const RecordType *in_block = block.Schema.Find(first.Name);
            ASSERT_NE(nullptr, in_block) << name;
            EXPECT_EQ(TypeText(first), TypeText(*in_block)) << name;
            for (size_t i = 1; i < part.Schema.GetCount(); ++i)
            {
                const RecordType &type = part.Schema.GetType(i);
                const auto in_nested = nested.emplace(type.Name.GetCStr(), TypeText(type));
                EXPECT_EQ(in_nested.first->second, TypeText(type)) << "two tables are named " << type.Name.GetCStr();
            }
        }
    }
    for (const auto &type : nested)
    {
        const auto as_stored = stored_texts.find(type.first);
        if (as_stored != stored_texts.end())
            EXPECT_EQ(as_stored->second, type.second) << "two tables are named " << type.first;
    }
}

// The legacy reader takes a character's "process idle this time" byte as set when it is 1, and as not set when it is
// anything else, as the engine only ever tests for 1; a component built by hand in the legacy layout
TEST(Savegame, ProcessIdleThisTimeIsOneByte)
{
    Game &game = Game::Current();
    TestCharacters characters(1);
    size_t at = 0;
    const std::vector<uint8_t> data = LegacyCharacterData(at);
    ASSERT_LT(at, data.size());
    for (const auto &[byte, expected] : {std::pair<uint8_t, bool>{0, false}, {1, true}, {2, false}, {255, false}})
    {
        std::vector<uint8_t> with_byte = data;
        with_byte[at] = byte;
        const std::vector<uint8_t> buf = MakeComponentList("Characters", kCharSvgVersion_Current, with_byte);
        TestCharacters::Reset(1);
        game.Characters[0].ProcessIdleThisTime = !expected;
        Stream in(std::make_unique<VectorStream>(buf));
        PreservedParams pp;
        RestoredData r_data;
        HSaveError err = SavegameComponents::ReadAll(&in, kSvgVersion_Current, kSaveCmp_Characters, pp, r_data);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ(expected, game.Characters[0].ProcessIdleThisTime) << "byte " << int(byte);
    }
}

// A block whose schema leaves a field out (the part form, AddRecordTypePart) gives the others and leaves that one as
// the game has it, its starting value
TEST(Savegame, FieldThatABlockLacksKeepsTheGamesValue)
{
    Game &game = Game::Current();
    TestCharacters characters(1);
    Character saved;
    saved.X = 101;
    saved.Y = 151;
    RecordSchema schema;
    AddRecordTypePart<CharacterDef>(schema, [](const char *name) { return std::strcmp(name, "X") != 0; });
    AddRecordType<CharacterState>(schema);
    const std::vector<uint8_t> data =
        CharactersBlockData(1, schema, {0},
                            [&](RecordOutput &rec, size_t)
                            {
                                rec.WriteCount(2);
                                rec.WriteInt(TypeIndex(schema, "CharacterDef"));
                                WriteRecord<CharacterDef>(saved, rec, *schema.Find("CharacterDef"));
                                rec.WriteInt(TypeIndex(schema, "CharacterState"));
                                WriteRecord<CharacterState>(saved, rec);
                            });
    HSaveError err =
        RestoreBlocks(MakeBlockList("Characters", data, static_cast<int32_t>(data.size())), kSaveCmp_Characters);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(Character().X, game.Characters[0].X);
    EXPECT_EQ(151, game.Characters[0].Y);
}

// A block that has a record type and a field that the engine does not (a later engine's) is read: they are read past
// by their saved shapes, and the rest comes back
TEST(Savegame, TypeAndFieldThatTheEngineLacksAreReadPast)
{
    Game &game = Game::Current();
    TestCharacters characters(1);
    Character saved;
    AlterFields<CharacterDef>(saved);
    AlterFields<CharacterState>(saved);
    RecordSchema schema;
    // the definition's type with a field at its end that the engine has not
    RecordType &def_type = const_cast<RecordType &>(AddRecordType<CharacterDef>(schema));
    def_type.Fields.push_back({"FieldOfALaterEngine", ValueShape::Of(FieldKind::Int)});
    RecordType &later_type = schema.Add("TypeOfALaterEngine");
    later_type.Fields.push_back({"Text", ValueShape::Of(FieldKind::String)});
    later_type.Fields.push_back({"Numbers", ValueShape::ListOf(ValueShape::Of(FieldKind::Int))});
    AddRecordType<CharacterState>(schema);
    const std::vector<uint8_t> data = CharactersBlockData(1, schema, {0},
                                                          [&](RecordOutput &rec, size_t)
                                                          {
                                                              rec.WriteCount(3);
                                                              rec.WriteInt(TypeIndex(schema, "CharacterDef"));
                                                              WriteRecord<CharacterDef>(saved, rec);
                                                              rec.WriteInt(77);
                                                              rec.WriteInt(TypeIndex(schema, "TypeOfALaterEngine"));
                                                              rec.WriteString("later");
                                                              rec.WriteCount(2);
                                                              rec.WriteInt(1);
                                                              rec.WriteInt(2);
                                                              rec.WriteInt(TypeIndex(schema, "CharacterState"));
                                                              WriteRecord<CharacterState>(saved, rec);
                                                          });
    HSaveError err =
        RestoreBlocks(MakeBlockList("Characters", data, static_cast<int32_t>(data.size())), kSaveCmp_Characters);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ("", CharacterDiff(saved, game.Characters[0]));
}

// An entity list holds any of its objects, in any order: the ones it holds come back, the others keep the game's state
TEST(Savegame, ObjectsLeftOutOfAListKeepTheGamesState)
{
    Game &game = Game::Current();
    TestCharacters characters(3);
    std::vector<Character> saved(3);
    for (int i = 0; i < 3; ++i)
    {
        AlterFields<CharacterDef>(saved[i]);
        AlterFields<CharacterState>(saved[i]);
        saved[i].X = 100 + i;
    }
    RecordSchema schema;
    AddRecordType<CharacterDef>(schema);
    AddRecordType<CharacterState>(schema);
    const std::vector<uint8_t> data = CharactersBlockData(3, schema, {2, 0}, [&](RecordOutput &rec, size_t i)
                                                          { WriteCharacterSet(saved[i], schema, rec); });
    HSaveError err =
        RestoreBlocks(MakeBlockList("Characters", data, static_cast<int32_t>(data.size())), kSaveCmp_Characters);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ("", CharacterDiff(saved[0], game.Characters[0]));
    EXPECT_EQ("", CharacterDiff(Character(), game.Characters[1]));
    EXPECT_EQ("", CharacterDiff(saved[2], game.Characters[2]));
}

// A list that holds no object may have an empty schema (no record type) in the place of its schema, as the writer gives
// it when it leaves every object out: the list is read, and the game keeps its state
TEST(Savegame, ListWithAnEmptySchemaAndNoObjectIsRead)
{
    Game &game = Game::Current();
    TestCharacters characters(2);
    game.Characters[1].X = 123;
    const std::vector<uint8_t> data =
        CharactersBlockData(2, RecordSchema(), {}, [](RecordOutput &, size_t) { FAIL() << "no object is written"; });
    HSaveError err =
        RestoreBlocks(MakeBlockList("Characters", data, static_cast<int32_t>(data.size())), kSaveCmp_Characters);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(123, game.Characters[1].X);
    EXPECT_EQ("", CharacterDiff(Character(), game.Characters[0]));
}

// The blocks that hold an entity list, whose objects equal to a baseline's the writer leaves out, are those of the
// audio types, the characters, the dialogs, the inventory items, the mouse cursors and the views
TEST(Savegame, BlocksWithEntityListsAreTheirSelectionsOnly)
{
    for (SaveCmpSelection cmp : {kSaveCmp_Audio, kSaveCmp_Characters, kSaveCmp_Dialogs, kSaveCmp_InvItems,
                                 kSaveCmp_Cursors, kSaveCmp_Views, kSaveCmp_All})
        EXPECT_TRUE(SavegameBlocks::HoldsEntityLists(cmp)) << cmp;
    const SaveCmpSelection others =
        static_cast<SaveCmpSelection>(kSaveCmp_All & ~(kSaveCmp_Audio | kSaveCmp_Characters | kSaveCmp_Dialogs |
                                                       kSaveCmp_InvItems | kSaveCmp_Cursors | kSaveCmp_Views));
    EXPECT_FALSE(SavegameBlocks::HoldsEntityLists(others));
    EXPECT_FALSE(SavegameBlocks::HoldsEntityLists(kSaveCmp_None));
}

// An object of a list longer than the game's is refused with the list as a longer list is (AssertGameContent), and read
// past when the restore allows more; an index outside the saved list is an error
TEST(Savegame, ObjectPastTheGamesListIsReadPast)
{
    Game &game = Game::Current();
    TestCharacters characters(2);
    std::vector<Character> saved(3);
    for (int i = 0; i < 3; ++i)
        saved[i].X = 100 + i;
    RecordSchema schema;
    AddRecordType<CharacterDef>(schema);
    AddRecordType<CharacterState>(schema);
    const auto write = [&](RecordOutput &rec, size_t i) { WriteCharacterSet(saved[i], schema, rec); };
    std::vector<uint8_t> data = CharactersBlockData(3, schema, {0, 2, 1}, write);
    const std::vector<uint8_t> longer = MakeBlockList("Characters", data, static_cast<int32_t>(data.size()));
    {
        RestoredData r_data;
        HSaveError err = RestoreBlocks(longer, kSaveCmp_Characters, r_data);
        ASSERT_FALSE(err);
        EXPECT_NE(std::string::npos,
                  std::string(err->FullMessage().GetCStr()).find("Mismatching number of Characters (game: 2, save: 3)"))
            << err->FullMessage().GetCStr();
    }
    {
        TestCharacters::Reset(2);
        RestoredData r_data;
        r_data.Result.RestoreFlags = kSaveRestore_AllowMismatchExtra;
        HSaveError err = RestoreBlocks(longer, kSaveCmp_Characters, r_data);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_NE(0, r_data.Result.RestoreFlags & kSaveRestore_ExtraDataInSave);
        EXPECT_EQ(3u, r_data.DataCounts.Characters);
        ASSERT_EQ(2u, game.Characters.size());
        EXPECT_EQ(100, game.Characters[0].X);
        EXPECT_EQ(101, game.Characters[1].X);
    }
    {
        data = CharactersBlockData(2, schema, {0, 2}, write);
        TestCharacters::Reset(2);
        HSaveError err =
            RestoreBlocks(MakeBlockList("Characters", data, static_cast<int32_t>(data.size())), kSaveCmp_Characters);
        ASSERT_FALSE(err);
        EXPECT_TRUE(HasErrorCode(err, kSvgErr_InconsistentData)) << err->FullMessage().GetCStr();
    }
}

// The script names of an entity list are read within the block: a list whose names end with the block, or a name whose
// length is more than the block holds, is an error of the data (RecordInput), not a read past the block
TEST(Savegame, ListNamesThatRunPastTheBlockAreRefused)
{
    TestCharacters characters(2);
    std::vector<uint8_t> truncated;
    {
        Stream out(std::make_unique<VectorStream>(truncated, kStream_Write));
        RecordOutput rec(&out);
        rec.WriteInt(2);
        rec.WriteString(CharacterScriptName(0)); // the second name is missing, and all that follows it
    }
    std::vector<uint8_t> too_long;
    {
        Stream out(std::make_unique<VectorStream>(too_long, kStream_Write));
        RecordOutput rec(&out);
        rec.WriteInt(2);
        rec.WriteCount(1000); // a name of 1000 bytes, of which the block holds three
        out.Write("abc", 3);
    }
    for (const std::vector<uint8_t> *data : {&truncated, &too_long})
    {
        for (const bool prescan : {false, true})
        {
            SCOPED_TRACE(testing::Message()
                         << (data == &truncated ? "truncated" : "too long") << (prescan ? ", prescan" : ""));
            const std::vector<uint8_t> buf = MakeBlockList("Characters", *data, static_cast<int32_t>(data->size()));
            RestoredData r_data;
            HSaveError err;
            if (prescan)
            {
                Stream in(std::make_unique<VectorStream>(buf));
                PreservedParams pp;
                err = SavegameBlocks::PrescanAll(&in, kSaveRev_Current, kSaveCmp_Characters, pp, r_data);
            }
            else
            {
                err = RestoreBlocks(buf, kSaveCmp_Characters, r_data);
            }
            ASSERT_FALSE(err);
            EXPECT_TRUE(HasErrorCode(err, kSvgErr_InconsistentData)) << err->FullMessage().GetCStr();
        }
    }
}

// A block of a save of revision 1 (kSaveRev_First) holds no script names: the list's schema follows its length, and the
// block is read as that revision wrote it; the same bytes are not a block of the current revision
TEST(Savegame, ListWithoutNamesOfRevision1IsRead)
{
    Game &game = Game::Current();
    TestCharacters characters(2);
    Character saved;
    saved.X = 77;
    RecordSchema schema;
    AddRecordType<CharacterDef>(schema);
    AddRecordType<CharacterState>(schema);
    std::vector<uint8_t> data;
    {
        Stream out(std::make_unique<VectorStream>(data, kStream_Write));
        RecordOutput rec(&out);
        rec.WriteInt(2);
        schema.Write(&out);
        rec.WriteCount(1);
        rec.WriteInt(1);
        WriteCharacterSet(saved, schema, rec);
    }
    const std::vector<uint8_t> buf = MakeBlockList("Characters", data, static_cast<int32_t>(data.size()));
    {
        Stream in(std::make_unique<VectorStream>(buf));
        PreservedParams pp;
        RestoredData r_data;
        HSaveError err = SavegameBlocks::ReadAll(&in, kSaveRev_First, kSaveCmp_Characters, pp, r_data);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ(77, game.Characters[1].X);
        EXPECT_EQ(Character().X, game.Characters[0].X);
    }
    TestCharacters::Reset(2);
    HSaveError err = RestoreBlocks(buf, kSaveCmp_Characters);
    EXPECT_FALSE(err);
}
