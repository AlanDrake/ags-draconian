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
// Compatibility contract C1 (docs/refactor/PLAN.md): game data built by released AGS 4 editors
// keeps loading. The fixtures in data/compat/<version>/ are the Sierra-style template built by
// each release (data/compat/make_fixtures.py); the engine runs them in the compat_* ctest cases.
// Game data older than 3.99 and rooms older than 4.0 (decision D1) are refused when their header is
// read.
//
//=============================================================================
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/assetmanager.h"
#include "game/audio_clip_def.h"
#include "game/audio_clip_type_def.h"
#include "game/character_def.h"
#include "game/dialog_def.h"
#include "game/game_def.h"
#include "game/inventory_item_def.h"
#include "game/main_game_file.h"
#include "game/mouse_cursor_def.h"
#include "game/room_def.h"
#include "game/room_file.h"
#include "game/roomstruct.h"
#include "game/view_def.h"
#include "gtest/gtest.h"
#include "gui/guimain.h"
#include "script/cc_common.h"
#include "script/cc_script.h"
#include "util/field_table.h"
#include "util/file.h"
#include "util/memorystream.h"
#include "util/path.h"
#include "util/stream.h"
#include "util/string_utils.h"

using namespace AGS::Common;

// The script loader reports errors through these; the engine and the tools define their own.
// Not in common_stubs.cpp: the MSBuild Tools.Test links that with Tools/data/cc_script_stubs.cpp.
String cc_format_error(const String &message)
{
    return message;
}

String cc_get_callstack(int max_lines)
{
    return {};
}

namespace
{

struct CompatFixture
{
    const char *Version;      // fixture directory
    const char *CompiledWith; // the editor's version string in the game data
    GameDataVersion DataVersion;
    RoomFileVersion RoomVersion;
};

// The earliest AGS 4 release available and the latest; 3.99 alphas are not covered (LOG.md, 1.2)
const CompatFixture CompatFixtures[] = {
    {"4.0.0.27", "4.00.00.27", kGameVersion_400_27, kRoomVersion_400_26},
    {"4.0.0.30", "4.00.00.30", kGameVersion_400_29, kRoomVersion_400_26},
};

String FixturePackage(const CompatFixture &fx)
{
    return Path::ConcatPaths(Path::ConcatPaths(COMPAT_FIXTURES_DIR, fx.Version), "game.ags");
}

class GameCompat : public ::testing::TestWithParam<CompatFixture>
{
};

} // namespace

TEST_P(GameCompat, MainGameData)
{
    const CompatFixture &fx = GetParam();
    AssetManager mgr;
    ASSERT_EQ(mgr.AddLibrary(FixturePackage(fx)), kAssetNoError) << FixturePackage(fx).GetCStr();

    MainGameSource src;
    HGameFileError err = OpenMainGameFileFromDefaultAsset(src, &mgr);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(src.DataVersion, fx.DataVersion);
    EXPECT_STREQ(src.CompiledWith.GetCStr(), fx.CompiledWith);

    GameDef game;
    LoadedGameEntities ents(game);
    err = ReadGameData(ents, std::move(src.InputStream), src.DataVersion, src.CompiledWith);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    err = UpdateGameData(ents, src.DataVersion);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();

    EXPECT_STREQ(game.Name.GetCStr(), "Sierra-style");
    ASSERT_EQ(game.CharacterCount, 1);
    EXPECT_STREQ(game.Characters[0].ScriptName.GetCStr(), "cEgo");
    ASSERT_EQ(game.InventoryItemCount, 3); // item 0 is reserved
    EXPECT_STREQ(game.InventoryItemScriptNames[1].GetCStr(), "iBlueCup");
    EXPECT_STREQ(game.InventoryItemScriptNames[2].GetCStr(), "iKey");
    ASSERT_EQ(game.GuiCount, 9);
    ASSERT_EQ(game.Guis.size(), 9u);
    EXPECT_STREQ(game.Guis[0].GetName().GetCStr(), "gStatusline");
    EXPECT_STREQ(game.Guis[8].GetName().GetCStr(), "gExitGame");
    EXPECT_EQ(game.ViewCount, 1);
    EXPECT_EQ(game.Views.size(), 1u);
    EXPECT_EQ(game.DialogCount, 0);
    EXPECT_EQ(game.FontCount, 3);
    EXPECT_EQ(game.MouseCursorCount, 10);
    ASSERT_TRUE(game.GlobalScript);
    EXPECT_TRUE(game.DialogScript);
    ASSERT_EQ(game.ScriptModules.size(), 1u); // KeyboardMovement
    ASSERT_EQ(game.ScriptModuleNames.size(), 1u);
    EXPECT_STREQ(game.ScriptModuleNames[0].GetCStr(), "KeyboardMovement.asc");
}

TEST_P(GameCompat, Room)
{
    const CompatFixture &fx = GetParam();
    AssetManager mgr;
    ASSERT_EQ(mgr.AddLibrary(FixturePackage(fx)), kAssetNoError) << FixturePackage(fx).GetCStr();

    RoomDataSource src("room1.crm", mgr.OpenAsset("room1.crm"));
    ASSERT_TRUE(src.InputStream);
    HRoomFileError err = OpenRoomFile(src);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    // The room format version that task 3.4 must keep loading
    EXPECT_EQ(src.DataVersion, fx.RoomVersion);

    RoomStruct room;
    err = ReadRoomData(&room, std::move(src.InputStream), src.DataVersion);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();

    EXPECT_EQ(room.Width, 320);
    EXPECT_EQ(room.Height, 200);
    EXPECT_EQ(room.BgFrameCount, 1u);
    // The counts are the format's fixed slot numbers, every slot is written
    EXPECT_EQ(room.HotspotCount, 50u);
    EXPECT_EQ(room.RegionCount, 16u);
    EXPECT_EQ(room.WalkAreaCount, 16u);
    EXPECT_EQ(room.WalkBehindCount, 16u);
    EXPECT_STREQ(room.Hotspots[1].ScriptName.GetCStr(), "hGlowingOrb");
    EXPECT_EQ(room.Objects.size(), 0u);
    ASSERT_TRUE(room.CompiledScript);
}

namespace
{

// The bytes that a record's writer gives
template <typename T>
std::vector<uint8_t> WrittenBytes(const T &record)
{
    std::vector<uint8_t> data;
    {
        Stream out(std::make_unique<VectorStream>(data, kStream_Write));
        record.WriteToFile(&out);
    }
    return data;
}

} // namespace

// The guard of C1 that needs no engine: each record of a released editor's game file, read by its reader and written
// again by its writer, gives the bytes it was read from. The main game data is read here in the order of ReadGameData,
// with the readers it calls, so that the position before and after each record is known.
TEST_P(GameCompat, RecordsAreWrittenAsTheyWereRead)
{
    const CompatFixture &fx = GetParam();
    AssetManager mgr;
    ASSERT_EQ(mgr.AddLibrary(FixturePackage(fx)), kAssetNoError) << FixturePackage(fx).GetCStr();
    MainGameSource src;
    HGameFileError err = OpenMainGameFileFromDefaultAsset(src, &mgr);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    const GameDataVersion data_ver = src.DataVersion;
    // the main game data after the file header, in memory
    const soff_t header_size = src.InputStream->GetPosition();
    std::vector<uint8_t> data(static_cast<size_t>(src.InputStream->GetLength() - header_size));
    src.InputStream->Read(data.data(), data.size());
    Stream in(std::make_unique<VectorStream>(data));

    // Expects the record's writer to give the bytes from begin to where its reader stopped
    auto expect_written_as_read = [&](const auto &record, soff_t begin, const char *what, size_t index)
    {
        const std::vector<uint8_t> read(data.begin() + begin, data.begin() + in.GetPosition());
        EXPECT_EQ(read, WrittenBytes(record)) << what << " " << index;
    };

    GameDef game;
    GameDef::SerializeInfo info;
    game.ReadFromFile(&in, data_ver, info);
    game.read_savegame_info(&in, data_ver);
    game.read_font_infos(&in, data_ver);
    in.Seek(in.ReadInt32()); // the sprite flags, a byte each (ReadSpriteFlags)

    game.InventoryItems.resize(game.InventoryItemCount);
    for (size_t i = 0; i < game.InventoryItems.size(); ++i)
    {
        const soff_t begin = in.GetPosition();
        game.InventoryItems[i].ReadFromFile(&in, data_ver);
        expect_written_as_read(game.InventoryItems[i], begin, "inventory item", i);
    }
    game.MouseCursors.resize(game.MouseCursorCount);
    for (size_t i = 0; i < game.MouseCursors.size(); ++i)
    {
        const soff_t begin = in.GetPosition();
        game.MouseCursors[i].ReadFromFile(&in);
        expect_written_as_read(game.MouseCursors[i], begin, "cursor", i);
    }

    HError inter_err = game.read_interaction_scripts(&in, data_ver);
    ASSERT_TRUE(inter_err) << inter_err->FullMessage().GetCStr();
    if (info.HasWordsDict)
        game.read_words_dictionary(&in);
    if (info.HasCCScript)
    {
        // the global script, the dialog script, then the script modules (TryReadScript, ReadScriptModules)
        for (const char *script : {"global script", "dialog script"})
            ASSERT_TRUE(UScript(ccScript::CreateFromStream(&in))) << script;
        const int count = in.ReadInt32();
        for (int i = 0; i < count; ++i)
            ASSERT_TRUE(UScript(ccScript::CreateFromStream(&in))) << "script module " << i;
    }

    game.Views.resize(game.ViewCount);
    for (size_t i = 0; i < game.Views.size(); ++i)
    {
        const soff_t begin = in.GetPosition();
        game.Views[i].ReadFromFile(&in);
        expect_written_as_read(game.Views[i], begin, "view", i);
    }

    // The fixtures' characters are older than the data version 4.0.0.33 and hold the legacy inventory array, which the
    // current format left out: their written bytes cannot be those of the file. The record is written, read back as
    // the current version, and written again: the two writes must be equal.
    ASSERT_LT(data_ver, kGameVersion_400_33);
    for (int i = 0; i < game.CharacterCount; ++i)
    {
        CharacterDef ch;
        ch.ReadFromFile(&in, data_ver);
        if (i == 0)
            EXPECT_STREQ("cEgo", ch.ScriptName.GetCStr()); // the reads are in step with the file
        const std::vector<uint8_t> first = WrittenBytes(ch);
        Stream first_in(std::make_unique<VectorStream>(first));
        CharacterDef read_back;
        read_back.ReadFromFile(&first_in, kGameVersion_Current);
        EXPECT_EQ(first_in.GetLength(), first_in.GetPosition()) << "character " << i;
        EXPECT_EQ(first, WrittenBytes(read_back)) << "character " << i;
    }

    game.read_lipsync(&in, data_ver);
    if (data_ver < kGameVersion_400_33)
        game.skip_messages(&in, info.HasMessages, data_ver);
    for (int i = 0; i < game.DialogCount; ++i)
    {
        DialogDef dialog;
        dialog.ReadFromFile_v321(&in);
    }
    GUIRefCollection guictrl_refs(game.GuiButtons, game.GuiInvWindows, game.GuiLabels, game.GuiListBoxes,
                                  game.GuiSliders, game.GuiTextBoxes);
    GuiVersion gui_version{};
    HError gui_err = GUI::ReadGUI(game.Guis, data_ver, gui_version, guictrl_refs, &in);
    ASSERT_TRUE(gui_err) << gui_err->FullMessage().GetCStr();
    // the plugins (ReadPlugins): the block's version, then each plugin's name and data
    ASSERT_EQ(1, in.ReadInt32());
    const int plugin_count = in.ReadInt32();
    for (int i = 0; i < plugin_count; ++i)
    {
        String::FromStream(&in);
        in.Seek(in.ReadInt32());
    }
    err = game.read_customprops(&in, data_ver);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();

    // the audio block (GameDef::read_audio)
    const int type_count = in.ReadInt32();
    for (int i = 0; i < type_count; ++i)
    {
        const soff_t begin = in.GetPosition();
        AudioClipTypeDef type;
        type.ReadFromFile(&in);
        expect_written_as_read(type, begin, "audio type", i);
    }
    const int clip_count = in.ReadInt32(); // none in the fixtures: GameCompatRecord.AudioClip* checks the clip
    for (int i = 0; i < clip_count; ++i)
    {
        const soff_t begin = in.GetPosition();
        AudioClipDef clip;
        clip.ReadFromFile(&in);
        expect_written_as_read(clip, begin, "audio clip", i);
    }
    in.ReadInt32(); // [DEPRECATED]
    game.read_room_names(&in, data_ver);
    // the reads are in step with the file: the main data ends where the extensions begin
    EXPECT_EQ(static_cast<soff_t>(info.ExtensionOffset), header_size + in.GetPosition());
}

INSTANTIATE_TEST_SUITE_P(Releases, GameCompat, ::testing::ValuesIn(CompatFixtures),
                         [](const ::testing::TestParamInfo<CompatFixture> &fixture)
                         {
                             std::string name = std::string("v") + fixture.param.Version;
                             for (char &c : name)
                                 if (c == '.')
                                     c = '_';
                             return name;
                         });

// The loader gives no view to a cursor whose view number is not one of the game's views (UpdateGameData), in data of
// the current version too; the other cursors keep theirs
TEST(GameLoader, CursorViewPastTheViewsBecomesNone)
{
    GameDef game;
    game.ViewCount = 2;
    const short views[] = {-1, 1, 2, 7};
    game.MouseCursorCount = static_cast<int>(std::size(views));
    game.MouseCursors.resize(std::size(views));
    for (size_t i = 0; i < std::size(views); ++i)
        game.MouseCursors[i].View = views[i];
    LoadedGameEntities ents(game);
    HGameFileError err = UpdateGameData(ents, kGameVersion_Current);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(-1, game.MouseCursors[0].View);
    EXPECT_EQ(1, game.MouseCursors[1].View);
    EXPECT_EQ(-1, game.MouseCursors[2].View);
    EXPECT_EQ(-1, game.MouseCursors[3].View);
}

// The loader makes a clip's id its index in the game's list, whatever id the game file holds (GameDef::read_audio,
// the audio block of the main game data)
TEST(GameLoader, AudioClipIdIsItsIndex)
{
    const int clip_count = 3;
    std::vector<uint8_t> data;
    {
        Stream out(std::make_unique<VectorStream>(data, kStream_Write));
        out.WriteInt32(0); // no audio types
        out.WriteInt32(clip_count);
        for (int i = 0; i < clip_count; ++i)
        {
            // a clip's record (AudioClipDef::ReadFromFile)
            out.WriteInt32(10 + i); // the id in the file
            out.WriteByteCount(0, LEGACY_AUDIOCLIP_SCRIPTNAMELENGTH + LEGACY_AUDIOCLIP_FILENAMELENGTH); // names
            out.WriteInt8(kAudioBundle_GamePak);
            out.WriteInt8(static_cast<int8_t>(i)); // type
            out.WriteInt8(eAudioFileOGG);
            out.WriteInt8(0); // repeat
            out.WriteInt8(0); // padding
            out.WriteInt16(50);
            out.WriteInt16(100);
            out.WriteInt16(0); // padding
            out.WriteInt32(0); // reserved
        }
        out.WriteInt32(0); // [DEPRECATED]
    }
    GameDef game;
    Stream in(std::make_unique<VectorStream>(data));
    HGameFileError err = game.read_audio(&in, kGameVersion_Current);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(in.GetLength(), in.GetPosition());
    ASSERT_EQ(static_cast<size_t>(clip_count), game.AudioClips.size());
    for (int i = 0; i < clip_count; ++i)
    {
        EXPECT_EQ(i, game.AudioClips[i].ID) << "clip " << i;
        EXPECT_EQ(i, game.AudioClips[i].Type) << "clip " << i;
    }
}

namespace
{

// Writes a main game file header as the tools do (WriteHeaderBlock in Tools/data/data_file_writer.cpp)
// and opens it: signature, data format version, the editor's version string, no required engine caps.
HGameFileError OpenGameHeader(int data_version, const char *compiled_with, MainGameSource &src)
{
    const String filename = String::FromFormat("GameHeader_%d.dta", data_version);
    {
        std::unique_ptr<Stream> out = File::CreateFile(filename);
        if (!out)
        {
            return new MainGameFileError(kMGFErr_FileOpenFailed, "Could not create %s", filename.GetCStr());
        }
        out->Write(MainGameSource::Signature.GetCStr(), MainGameSource::Signature.GetLength());
        out->WriteInt32(data_version);
        StrUtil::WriteString(compiled_with, out.get());
        out->WriteInt32(0);
    }
    HGameFileError err = OpenMainGameFile(filename, src);
    src.InputStream.reset(); // close the file before deleting it
    File::DeleteFile(filename);
    return err;
}

} // namespace

// D1: game data older than 3.99 is refused when the header is read, with an error that names the
// file's format version and the oldest supported one
TEST(GameDataVersion, OlderThan399IsRefused)
{
    // The first and the last 3.6 data formats
    const std::pair<int, const char *> versions[] = {{3060021, "3.6.0.21"}, {3060316, "3.6.3.16"}};
    for (const auto &version : versions)
    {
        MainGameSource src;
        HGameFileError err = OpenGameHeader(version.first, version.second, src);
        ASSERT_FALSE(err) << version.first;
        EXPECT_EQ(err->Code(), kMGFErr_FormatVersionNotSupported);
        const String message = err->FullMessage();
        EXPECT_TRUE(message.FindString(version.second) != String::NoIndex) << message.GetCStr();
        EXPECT_TRUE(message.FindString(String::FromFormat("%d", version.first)) != String::NoIndex)
            << message.GetCStr();
        EXPECT_TRUE(message.FindString(String::FromFormat("%d", kGameVersion_399)) != String::NoIndex)
            << message.GetCStr();
    }
}

TEST(GameDataVersion, From399IsOpened)
{
    MainGameSource src;
    HGameFileError err = OpenGameHeader(kGameVersion_399, "3.99.0.0", src);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(src.DataVersion, kGameVersion_399);
    EXPECT_STREQ(src.CompiledWith.GetCStr(), "3.99.0.0");
}

TEST(GameDataVersion, NewerThanEngineIsRefused)
{
    MainGameSource src;
    HGameFileError err = OpenGameHeader(kGameVersion_Current + 1, "9.0.0.0", src);
    ASSERT_FALSE(err);
    EXPECT_EQ(err->Code(), kMGFErr_FormatVersionNotSupported);
}

namespace
{

// Writes a room file header and opens it. A pre-4.0 room starts with its 16-bit version; a 4.0 room
// writes 0xFFFF there, then the signature, the 32-bit version and the editor's version string
// (WriteRoomHeader).
HRoomFileError OpenRoomHeader(int data_version, bool extended_header, RoomDataSource &src)
{
    const String filename = String::FromFormat("RoomHeader_%d.crm", data_version);
    {
        std::unique_ptr<Stream> out = File::CreateFile(filename);
        if (!out)
        {
            return new RoomFileError(kRoomFileErr_FileOpenFailed, "Could not create %s", filename.GetCStr());
        }
        if (extended_header)
        {
            out->WriteInt16(-1);
            out->Write(RoomDataSource::Signature.GetCStr(), RoomDataSource::Signature.GetLength());
            out->WriteInt32(data_version);
            StrUtil::WriteString("4.00.00.34", out.get());
        }
        else
        {
            out->WriteInt16(static_cast<int16_t>(data_version));
        }
    }
    HRoomFileError err = OpenRoomFile(filename, src);
    src.InputStream.reset(); // close the file before deleting it
    File::DeleteFile(filename);
    return err;
}

} // namespace

// D1: rooms older than 4.0 are refused when the header is read, with an error that names the file's
// format version and the oldest supported one
TEST(RoomDataVersion, OlderThan400IsRefused)
{
    // 3.5.0.8 (the oldest that upstream reads), 3.99 (the 4.0 alphas) and 3.6.3.15 (the last 3.x format),
    // all with the 16-bit header they were written with
    for (int version : {33, 40, 36315})
    {
        RoomDataSource src;
        HRoomFileError err = OpenRoomHeader(version, false, src);
        ASSERT_FALSE(err) << version;
        EXPECT_EQ(err->Code(), kRoomFileErr_FormatNotSupported);
        const String message = err->FullMessage();
        EXPECT_TRUE(message.FindString(String::FromFormat("version: %d,", version)) != String::NoIndex)
            << message.GetCStr();
        EXPECT_TRUE(message.FindString(String::FromFormat("supported %d -", kRoomVersion_400)) != String::NoIndex)
            << message.GetCStr();
    }
}

TEST(RoomDataVersion, From400IsOpened)
{
    RoomDataSource src;
    HRoomFileError err = OpenRoomHeader(kRoomVersion_400, true, src);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(src.DataVersion, kRoomVersion_400);
    EXPECT_STREQ(src.CompiledWith.GetCStr(), "4.00.00.34");
}

TEST(RoomDataVersion, NewerThanEngineIsRefused)
{
    RoomDataSource src;
    HRoomFileError err = OpenRoomHeader(kRoomVersion_Current + 1, true, src);
    ASSERT_FALSE(err);
    EXPECT_EQ(err->Code(), kRoomFileErr_FormatNotSupported);
}

namespace
{

// A 4x4 8-bit image of zeros: the writer's own stand-in for a missing image is not initialised, so the
// bytes written for a room without images differ from one write to the next
PixelBuffer ZeroImage()
{
    PixelBuffer image(4, 4, kPxFmt_Indexed8);
    std::fill_n(image.GetData(), image.GetDataSize(), uint8_t(0));
    return image;
}

// Writes the room as the tools do and returns the bytes of the room file
std::vector<uint8_t> WriteRoomBytes(RoomDef &room)
{
    room.BgFrames[0].GraphicBuf = ZeroImage();
    room.HotspotMaskBuf = ZeroImage();
    room.RegionMaskBuf = ZeroImage();
    room.WalkAreaMaskBuf = ZeroImage();
    room.WalkBehindMaskBuf = ZeroImage();
    std::vector<uint8_t> data;
    {
        Stream out(std::make_unique<VectorStream>(data, kStream_Write));
        HRoomFileError err = WriteRoomData(&room, nullptr, &out, kRoomVersion_Current, "4.00.00.34");
        EXPECT_TRUE(err) << err->FullMessage().GetCStr();
    }
    return data;
}

} // namespace

// The room options block stores the player character's visibility as one byte: 1 when the character is
// hidden in this room, 0 when it is shown (any other value counts as hidden)
TEST(RoomOptions, PlayerCharacterByteRoundTrip)
{
    // The tools always write every slot of the format's fixed tables
    RoomDef room;
    room.HotspotCount = MAX_ROOM_HOTSPOTS;
    room.RegionCount = MAX_ROOM_REGIONS;
    room.WalkAreaCount = MAX_WALK_AREAS;
    room.WalkBehindCount = MAX_WALK_BEHINDS;
    room.BgFrameCount = 1;
    room.Options.ShowPlayerCharacter = false;
    const std::vector<uint8_t> hidden_bytes = WriteRoomBytes(room);
    room.Options.ShowPlayerCharacter = true;
    const std::vector<uint8_t> shown_bytes = WriteRoomBytes(room);
    // The two files differ in that one byte and nowhere else
    ASSERT_EQ(hidden_bytes.size(), shown_bytes.size());
    size_t diffs = 0;
    for (size_t i = 0; i < hidden_bytes.size(); ++i)
    {
        if (hidden_bytes[i] != shown_bytes[i])
        {
            ++diffs;
            EXPECT_EQ(hidden_bytes[i], 1u) << "at " << i;
            EXPECT_EQ(shown_bytes[i], 0u) << "at " << i;
        }
    }
    EXPECT_EQ(diffs, 1u);

    for (bool is_hidden : {true, false})
    {
        const std::vector<uint8_t> &bytes = is_hidden ? hidden_bytes : shown_bytes;
        RoomDataSource src("room.crm", std::make_unique<Stream>(std::make_unique<VectorStream>(bytes)));
        HRoomFileError err = OpenRoomFile(src);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        RoomDef read;
        err = ReadRoomData(&read, std::move(src.InputStream), src.DataVersion);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ(read.Options.ShowPlayerCharacter, !is_hidden);
    }
}

namespace
{

// Changes every field of an object, of every role (AlterFields)
template <typename T>
void AlterEveryField(T &object)
{
    for (FieldRole role : {FieldRole::Saved, FieldRole::FromDefinition, FieldRole::Derived, FieldRole::Transient})
        AlterFields(object, role);
}

// Writes the record, reads it back with read(record, stream) and returns the names of the fields that came back
// different (DiffFields' lines up to the colon)
template <typename T, typename Read>
std::vector<std::string> FieldsTheFileLacks(const T &record, Read read)
{
    const std::vector<uint8_t> data = WrittenBytes(record);
    Stream in(std::make_unique<VectorStream>(data));
    T read_back;
    read(read_back, &in);
    EXPECT_EQ(in.GetLength(), in.GetPosition()) << "the reader stops before the end of the record";
    std::vector<std::string> names;
    for (const String &line : DiffFields(record, read_back))
        names.emplace_back(line.Left(line.FindChar(':')).GetCStr());
    return names;
}

} // namespace

// The writers of the game file's records, from their field rows: a record with every field altered is written and read
// back, and comes back equal but for the fields that the record's part of the file does not hold, each named here with
// the reason. A field narrower in the file than in the record is altered to a value that fits.

TEST(GameCompatRecord, CharacterWritesWhatItReads)
{
    CharacterDef ch;
    AlterEveryField(ch);
    const std::vector<std::string> lacking = {
        "InventoryQuantity", // in the extension "v400_charinv"
        "Interactions",      // in the extension "v362_interevent2"
        "BlendMode",         // in the extension "ext_ags399"
        "GraphicAnchor",     // in the extension "v400_charopts2"
        "GraphicOffset",     // in the extension "v400_charopts2"
        "Properties",        // in the custom properties block
        "Events",            // in the extension "v400_eventtables"
    };
    EXPECT_EQ(lacking,
              FieldsTheFileLacks(ch, [](CharacterDef &c, Stream *in) { c.ReadFromFile(in, kGameVersion_Current); }));
}

TEST(GameCompatRecord, InventoryItemWritesWhatItReads)
{
    InventoryItemDef item;
    AlterEveryField(item);
    const std::vector<std::string> lacking = {
        "Properties",   // in the custom properties block
        "Interactions", // in the extension "v362_interevent2"
        "Events",       // in the extension "v400_eventtables"
    };
    EXPECT_EQ(lacking, FieldsTheFileLacks(item, [](InventoryItemDef &i, Stream *in)
                                          { i.ReadFromFile(in, kGameVersion_Current); }));
}

TEST(GameCompatRecord, MouseCursorWritesWhatItReads)
{
    MouseCursorDef cursor;
    AlterEveryField(cursor);
    const std::vector<std::string> lacking = {
        "Role",           // in the extension "v400_eventtables"
        "AnimationDelay", // in the extension "v360_cursors"
    };
    EXPECT_EQ(lacking, FieldsTheFileLacks(cursor, [](MouseCursorDef &c, Stream *in) { c.ReadFromFile(in); }));
}

TEST(GameCompatRecord, ViewWritesWhatItReads)
{
    ViewDef view;
    view.Initialize(2);
    view.Loops[0].Initialize(2);
    view.Loops[1].Initialize(1);
    AlterEveryField(view);
    // the counts are the lists' lengths in the file
    view.LoopCount = static_cast<int>(view.Loops.size());
    for (ViewLoopDef &loop : view.Loops)
        loop.FrameCount = static_cast<int>(loop.Frames.size());
    const std::vector<std::string> lacking = {
        // never in the file: reserved slots, written as zeros
        "Loops[0].Frames[0].ReservedForFuture",
        // in the extension "v400_viewevents"
        "Loops[0].Frames[0].EventName",
        "Loops[0].Frames[1].ReservedForFuture",
        "Loops[0].Frames[1].EventName",
        "Loops[1].Frames[0].ReservedForFuture",
        "Loops[1].Frames[0].EventName",
    };
    EXPECT_EQ(lacking, FieldsTheFileLacks(view, [](ViewDef &v, Stream *in) { v.ReadFromFile(in); }));
}

TEST(GameCompatRecord, AudioClipTypeWritesWhatItReads)
{
    AudioClipTypeDef type;
    AlterEveryField(type);
    EXPECT_EQ(std::vector<std::string>(),
              FieldsTheFileLacks(type, [](AudioClipTypeDef &t, Stream *in) { t.ReadFromFile(in); }));
}

TEST(GameCompatRecord, AudioClipWritesWhatItReads)
{
    AudioClipDef clip;
    AlterEveryField(clip);
    const std::vector<std::string> lacking = {
        "Properties", // in the extension "v400_customprops"
    };
    EXPECT_EQ(lacking, FieldsTheFileLacks(clip, [](AudioClipDef &c, Stream *in) { c.ReadFromFile(in); }));
}

// An empty loop keeps one frame for safety (ViewLoopDef::Initialize); the file holds none
TEST(GameCompatRecord, EmptyLoopWritesNoFrame)
{
    ViewDef view;
    view.Initialize(1);
    view.Loops[0].Initialize(0);
    ASSERT_EQ(1u, view.Loops[0].Frames.size());
    const std::vector<uint8_t> data = WrittenBytes(view);
    EXPECT_EQ(2u + 2u + 4u, data.size()); // the loop count, the frame count and the loop's flags
    Stream in(std::make_unique<VectorStream>(data));
    ViewDef read_back;
    read_back.ReadFromFile(&in);
    EXPECT_TRUE(DiffFields(view, read_back).empty());
}
