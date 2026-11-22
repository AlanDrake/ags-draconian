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
// The savegame file around the game data: SaveGame writes the signature, the
// revision, the description (engine and game identity, user text, screenshot)
// and the file format offsets; OpenSavegame reads them back and leaves the
// stream at the blocks, which then restore the game state. A file with the
// legacy signature goes to the legacy reader (the components). Files that are
// not saves, or saves of unsupported revisions and versions, are refused. The
// legacy files are made from a save of this engine by hand: the header keeps
// its layout. The files are written to a temporary directory.
//
//=============================================================================
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/save/savegame.h"
#include "game/save/savegame_components.h"
#include "game/save/savegame_internal.h"
#include "gfx/bitmap.h"
#include "gtest/gtest.h"
#include "main/engine.h"
#include "platform/base/engine_services.h"
#include "util/directory.h"
#include "util/file.h"
#include "util/memorystream.h"
#include "util/path.h"
#include "util/stream.h"
#include "util/string_types.h"
#include "util/string_utils.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// A small screenshot with a pattern that compression cannot hide
std::unique_ptr<Bitmap> MakeScreenshot()
{
    auto bmp = std::make_unique<Bitmap>(8, 6, 32);
    for (int y = 0; y < bmp->GetHeight(); ++y)
    {
        for (int x = 0; x < bmp->GetWidth(); ++x)
            bmp->PutPixel(x, y, (x * 31 + y * 7) | ((x ^ y) << 8) | 0xFF000000);
    }
    return bmp;
}

std::vector<uint8_t> ReadAllBytes(const String &path)
{
    std::vector<uint8_t> bytes;
    auto in = File::OpenFileRead(path);
    if (!in)
        return bytes;
    bytes.resize(static_cast<size_t>(in->GetLength()));
    in->Read(bytes.data(), bytes.size());
    return bytes;
}

void WriteAllBytes(const String &path, const std::vector<uint8_t> &bytes)
{
    auto out = File::CreateFile(path);
    ASSERT_TRUE(out);
    out->Write(bytes.data(), bytes.size());
}

} // namespace

// Fixture for the savegame file. The engine globals it touches, all reset in TearDown:
// - game.Guid, game.Name, game.UniqueID, game.BytesPerPixel: the game identity in the description
// - EngineServices::ResPaths.GamePak.Name, Game::LoadedDataVersion: the game data identity in the description
// - game.Play.MessageTimeLeft: a value of the game state, to see the components restored
// It writes save files to a directory of its own under the system's temporary directory.
class SavegameFile : public ::testing::Test
{
protected:
    void SetUp() override
    {
        Game &game = Game::Current();
        GameDef &game_def = game.MutableDef();
        // the dynamic sprites component reads the sprite table through the sprite cache, as the engine has it
        init_sprite_cache();
        // a name of its own, also when ctest runs the tests in parallel processes
        const auto *test = ::testing::UnitTest::GetInstance()->current_test_info();
        _dir = Path::ConcatPaths(TempRoot(),
                                 String::FromFormat("ags_savegame_file_test_%s_%llu", test->name(),
                                                    static_cast<unsigned long long>(
                                                        std::chrono::steady_clock::now().time_since_epoch().count())));
        ASSERT_TRUE(Directory::CreateDirectory(_dir)) << _dir.GetCStr();
        snprintf(game_def.Guid, sizeof(game_def.Guid), "%s", "{01234567-89AB-CDEF-0123-456789ABCDEF}");
        game_def.Name = "Savegame Test";
        game_def.UniqueID = 0x5A5A1234;
        game_def.BytesPerPixel = 4;
        EngineServices::Current().ResPaths.GamePak.Name = "test.ags";
        game.LoadedDataVersion = kGameVersion_Current;
    }

    void TearDown() override
    {
        Game &game = Game::Current();
        GameDef &game_def = game.MutableDef();
        for (const String &file : _files)
            File::DeleteFile(file);
        Directory::DeleteDirectory(_dir);
        game_def.Guid[0] = 0;
        game_def.Name = {};
        game_def.UniqueID = 0;
        game_def.BytesPerPixel = 0;
        EngineServices::Current().ResPaths.GamePak.Name = {};
        game.LoadedDataVersion = kGameVersion_Undefined;
        game.Play.MessageTimeLeft = 0;
    }

    // The system's temporary directory
    static String TempRoot()
    {
        for (const char *var : {"TMPDIR", "TEMP", "TMP"})
        {
            const char *value = getenv(var);
            if (value && *value)
                return value;
        }
        return "/tmp";
    }

    // A file in the test's directory, deleted at the end of the test
    String FilePath(const char *name)
    {
        _files.push_back(Path::ConcatPaths(_dir, name));
        return _files.back();
    }

    // Sets the int32 at a position, little-endian
    static void SetInt32(std::vector<uint8_t> &bytes, size_t pos, int32_t value)
    {
        ASSERT_GE(bytes.size(), pos + 4);
        for (int i = 0; i < 4; ++i)
            bytes[pos + i] = static_cast<uint8_t>(value >> (i * 8));
    }

    static int32_t Int32At(const std::vector<uint8_t> &bytes, size_t pos)
    {
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
            value |= static_cast<uint32_t>(bytes[pos + i]) << (i * 8);
        return static_cast<int32_t>(value);
    }

    // Sets the number that follows the signature: the revision of a save of this engine, the version of a legacy one
    static void SetFormatNumber(std::vector<uint8_t> &bytes, int32_t number, bool legacy)
    {
        SetInt32(bytes, (legacy ? SavegameSource::LegacySignature : SavegameSource::Signature).GetLength(), number);
    }

    // A save file of the legacy format made from a save of this engine (the header has the same layout after the
    // signature): the legacy signature, the version, the file format block with its offsets moved by the signatures'
    // difference, the description; then game_data in place of the blocks
    static std::vector<uint8_t> MakeLegacyFile(const std::vector<uint8_t> &save, int32_t version,
                                               const std::vector<uint8_t> &game_data)
    {
        const size_t sig_len = SavegameSource::Signature.GetLength();
        const size_t legacy_len = SavegameSource::LegacySignature.GetLength();
        const int32_t shift = static_cast<int32_t>(legacy_len) - static_cast<int32_t>(sig_len);
        // the file format block: FileFormatSize, Flags, EnvInfoOffset, UserDescOffset, GameDataOffset
        const size_t block_pos = sig_len + 4;
        const int32_t game_data_offset = Int32At(save, block_pos + 16);
        std::vector<uint8_t> legacy(SavegameSource::LegacySignature.GetCStr(),
                                    SavegameSource::LegacySignature.GetCStr() + legacy_len);
        legacy.insert(legacy.end(), save.begin() + sig_len, save.begin() + game_data_offset);
        SetFormatNumber(legacy, version, true);
        for (size_t offset = 8; offset <= 16; offset += 4)
            SetInt32(legacy, legacy_len + 4 + offset, Int32At(legacy, legacy_len + 4 + offset) + shift);
        legacy.insert(legacy.end(), game_data.begin(), game_data.end());
        return legacy;
    }

    // A component list of the legacy format with a "Game Info" component of the info map (one pair)
    static std::vector<uint8_t> LegacyGameInfo(const std::string &key, const std::string &value)
    {
        std::vector<uint8_t> data;
        {
            Stream out(std::make_unique<VectorStream>(data, kStream_Write));
            StringMap info;
            info[key.c_str()] = value.c_str();
            StrUtil::WriteStringMap(info, &out);
        }
        std::vector<uint8_t> list;
        const std::string head = "<Components><Game Info>";
        list.insert(list.end(), head.begin(), head.end());
        for (int32_t value_of : {24, 0, 0, static_cast<int32_t>(data.size()), static_cast<int32_t>(data.size()), 0})
        {
            for (int i = 0; i < 4; ++i)
                list.push_back(static_cast<uint8_t>(value_of >> (i * 8)));
        }
        list.insert(list.end(), data.begin(), data.end());
        const std::string tail = "</Game Info></Components>";
        list.insert(list.end(), tail.begin(), tail.end());
        return list;
    }

    String _dir;
    std::vector<String> _files;
};

TEST_F(SavegameFile, DescriptionIsReadBack)
{
    const String path = FilePath("agssave.001");
    const auto screenshot = MakeScreenshot();
    HSaveError err = SaveGame(path, "Before the boss", screenshot.get(), kSaveCmp_GameState, false);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_TRUE(DoesSavegameExist(path));

    SavegameSource src;
    SavegameDescription desc;
    err = OpenSavegame(path, src, desc, kSvgDesc_All);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_FALSE(src.DataFormat.IsLegacy);
    EXPECT_EQ(kSaveRev_Current, src.DataFormat.Revision);
    EXPECT_STREQ(get_engine_name(), desc.EngineName.GetCStr());
    EXPECT_STREQ(EngineServices::Current().Version.LongString.GetCStr(), desc.EngineVersion.LongString.GetCStr());
    EXPECT_STREQ("{01234567-89AB-CDEF-0123-456789ABCDEF}", desc.GameGuid.GetCStr());
    EXPECT_STREQ("Savegame Test", desc.GameTitle.GetCStr());
    EXPECT_STREQ("test.ags", desc.MainDataFilename.GetCStr());
    EXPECT_EQ(kGameVersion_Current, desc.MainDataVersion);
    EXPECT_EQ(32, desc.ColorDepth);
    EXPECT_EQ(0x5A5A1234, desc.LegacyID);
    EXPECT_STREQ("Before the boss", desc.UserText.GetCStr());
    EXPECT_EQ(0u, desc.Format.Flags & kSvgFmt_DeflateComponents);

    // the screenshot comes back pixel for pixel (it is always compressed)
    ASSERT_TRUE(desc.UserImage);
    ASSERT_EQ(screenshot->GetSize(), desc.UserImage->GetSize());
    for (int y = 0; y < screenshot->GetHeight(); ++y)
    {
        for (int x = 0; x < screenshot->GetWidth(); ++x)
            EXPECT_EQ(screenshot->GetPixel(x, y), desc.UserImage->GetPixel(x, y)) << x << "," << y;
    }
    // the stream is left at the game data
    ASSERT_TRUE(src.InputStream);
    EXPECT_EQ(desc.Format.GameDataOffset, src.InputStream->GetPosition());
}

// The file starts with the signature of the save format of the revisions, then the revision
TEST_F(SavegameFile, SignatureAndRevisionAreWritten)
{
    const String path = FilePath("agssave.007");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    const std::vector<uint8_t> bytes = ReadAllBytes(path);
    const std::string signature = "AGS Draconian saved game";
    ASSERT_GT(bytes.size(), signature.size() + 4);
    EXPECT_EQ(signature, std::string(bytes.begin(), bytes.begin() + signature.size()));
    EXPECT_EQ(static_cast<int32_t>(kSaveRev_Current), Int32At(bytes, signature.size()));
}

TEST_F(SavegameFile, ComponentsFollowTheDescription)
{
    Game &game = Game::Current();
    const String path = FilePath("agssave.002");
    for (bool compress : {false, true})
    {
        game.Play.MessageTimeLeft = 4321;
        HSaveError err = SaveGame(path, "text", nullptr, kSaveCmp_GameState, compress);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        game.Play.MessageTimeLeft = 0;

        SavegameSource src;
        SavegameDescription desc;
        err = OpenSavegame(path, src, desc, kSvgDesc_All);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ(compress, (desc.Format.Flags & kSvgFmt_DeflateComponents) != 0);
        EXPECT_FALSE(desc.UserImage);

        PreservedParams pp;
        RestoredData r_data;
        // SaveGame adds the object sprites to a selection without the dynamic sprites
        const auto written = static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_ObjectSprites);
        err = ReadGameData(src.InputStream.get(), src.DataFormat, written, pp, r_data);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ(4321, game.Play.MessageTimeLeft) << "compress " << compress;
    }
}

TEST_F(SavegameFile, DescriptionPartsCanBeLeftOut)
{
    const String path = FilePath("agssave.003");
    const auto screenshot = MakeScreenshot();
    ASSERT_TRUE(SaveGame(path, "only the text", screenshot.get(), kSaveCmp_GameState, false));

    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, desc, kSvgDesc_UserText);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_STREQ("only the text", desc.UserText.GetCStr());
    EXPECT_FALSE(desc.UserImage);
    EXPECT_TRUE(desc.GameGuid.IsEmpty());
    EXPECT_TRUE(desc.EngineName.IsEmpty());

    SavegameDescription env;
    err = OpenSavegame(path, env, kSvgDesc_EnvInfo);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_TRUE(env.UserText.IsEmpty());
    EXPECT_STREQ("Savegame Test", env.GameTitle.GetCStr());
}

TEST_F(SavegameFile, MissingFileIsReported)
{
    const String path = FilePath("no_such_save.999");
    EXPECT_FALSE(DoesSavegameExist(path));
    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, desc);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_FileOpenFailed, err->Code());
}

TEST_F(SavegameFile, FileThatIsNotASaveIsRefused)
{
    const String path = FilePath("not_a_save.txt");
    const std::string text = "This is a text file, long enough to look like it has a header of some sort.";
    WriteAllBytes(path, std::vector<uint8_t>(text.begin(), text.end()));
    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, desc);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_SignatureFailed, err->Code());
}

// A legacy save (built by hand) older than the first 4.0 format is refused, by its version
TEST_F(SavegameFile, SaveOlderThan400IsRefused)
{
    const String path = FilePath("agssave.004");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    std::vector<uint8_t> bytes = MakeLegacyFile(ReadAllBytes(path), kSvgVersion_Current, {});
    ASSERT_GT(bytes.size(), SavegameSource::LegacySignature.GetLength() + 4);
    // 3.6.3 (which has the file format block too), 3.6.2, 3.5.1, the 3.99.99 engines, the first block format
    const int32_t versions[] = {3060300, 3060200, 13, 3999999, 20, 9};
    for (int32_t version : versions)
    {
        SetFormatNumber(bytes, version, true);
        WriteAllBytes(path, bytes);
        SavegameDescription desc;
        HSaveError err = OpenSavegame(path, desc);
        ASSERT_FALSE(err) << version;
        EXPECT_EQ(kSvgErr_FormatVersionNotSupported, err->Code()) << version;
        const std::string message = err->FullMessage().GetCStr();
        EXPECT_NE(std::string::npos, message.find(String::FromFormat("Required: %d,", version).GetCStr())) << message;
        EXPECT_NE(std::string::npos,
                  message.find(String::FromFormat("supported: 4000000 - %d.", kSvgVersion_Current).GetCStr()))
            << message;
    }
}

// A save of a revision above the engine's is refused, and the message names the engine that wrote it, which the header
// holds; a legacy save of a version above the last legacy one is refused too
TEST_F(SavegameFile, SaveNewerThanTheEngineIsRefused)
{
    const String path = FilePath("agssave.004");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    const std::vector<uint8_t> save = ReadAllBytes(path);
    std::vector<uint8_t> bytes = save;
    SetFormatNumber(bytes, kSaveRev_Current + 1, false);
    WriteAllBytes(path, bytes);
    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, desc);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_FormatVersionNotSupported, err->Code());
    const std::string message = err->FullMessage().GetCStr();
    const String expected = String::FromFormat(
        "written by %s %s, save revision %d; this engine reads up to %d", get_engine_name(),
        EngineServices::Current().Version.LongString.GetCStr(), kSaveRev_Current + 1, kSaveRev_Current);
    EXPECT_NE(std::string::npos, message.find(expected.GetCStr())) << message;

    bytes = MakeLegacyFile(save, kSvgVersion_Current + 1, {});
    WriteAllBytes(path, bytes);
    err = OpenSavegame(path, desc);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_FormatVersionNotSupported, err->Code());
}

// A save of a revision below kSaveRev_LowestSupported (the revisions 1 and 2, which development builds wrote) is refused
// when it is opened, for a restore and a prescan alike, and the message names the engine that wrote it and the
// revisions this one reads
TEST_F(SavegameFile, SaveOfARevisionBelowTheLowestSupportedIsRefused)
{
    const String path = FilePath("agssave.009");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    std::vector<uint8_t> bytes = ReadAllBytes(path);
    for (int32_t revision : {static_cast<int32_t>(kSaveRev_ListNames), static_cast<int32_t>(kSaveRev_First)})
    {
        SetFormatNumber(bytes, revision, false);
        WriteAllBytes(path, bytes);
        SavegameDescription desc;
        HSaveError err = OpenSavegame(path, desc);
        ASSERT_FALSE(err) << revision;
        EXPECT_EQ(kSvgErr_FormatVersionNotSupported, err->Code()) << revision;
        const std::string message = err->FullMessage().GetCStr();
        const String expected =
            String::FromFormat("written by %s %s, save revision %d; this engine reads revisions %d to %d.",
                               get_engine_name(), EngineServices::Current().Version.LongString.GetCStr(), revision,
                               kSaveRev_LowestSupported, kSaveRev_Current);
        EXPECT_NE(std::string::npos, message.find(expected.GetCStr())) << message;
    }
}

// A file with the legacy signature goes to the legacy reader: its description is read as a save's, and its game data
// are components (a "Game Info" one here, built by hand), which the blocks' reader would refuse
TEST_F(SavegameFile, LegacySignatureGoesToTheLegacyReader)
{
    const String path = FilePath("agssave.008");
    ASSERT_TRUE(SaveGame(path, "a legacy save", nullptr, kSaveCmp_GameState, false));
    WriteAllBytes(path, MakeLegacyFile(ReadAllBytes(path), kSvgVersion_Current, LegacyGameInfo("version", "1.2")));

    SavegameSource src;
    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, src, desc, kSvgDesc_All);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_TRUE(src.DataFormat.IsLegacy);
    EXPECT_EQ(kSvgVersion_Current, src.DataFormat.LegacyVersion);
    EXPECT_EQ(kSaveRev_Legacy, src.DataFormat.Revision);
    EXPECT_STREQ("a legacy save", desc.UserText.GetCStr());
    EXPECT_STREQ("Savegame Test", desc.GameTitle.GetCStr());

    PreservedParams pp;
    RestoredData r_data;
    err = ReadGameData(src.InputStream.get(), src.DataFormat, kSaveCmp_GameState, pp, r_data);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ASSERT_EQ(1u, r_data.DataCounts.GameInfo.count("version"));
    EXPECT_STREQ("1.2", r_data.DataCounts.GameInfo["version"].GetCStr());
}

// A file that is shorter than the signatures is refused, read no further than it goes
TEST_F(SavegameFile, ShortFileIsRefused)
{
    const String path = FilePath("short.sav");
    for (const std::string text : {"AGS", "AGS Draconian saved gam", "Adventure Game Studio"})
    {
        WriteAllBytes(path, std::vector<uint8_t>(text.begin(), text.end()));
        SavegameDescription desc;
        HSaveError err = OpenSavegame(path, desc);
        ASSERT_FALSE(err) << text;
        EXPECT_EQ(kSvgErr_SignatureFailed, err->Code()) << text;
    }
}

TEST_F(SavegameFile, DescriptionWithoutFileFormatBlockIsRead)
{
    // a 4.0 save older than 4.0.0.18 has no file format block after the format version, so its
    // description is found by sizes rather than offsets; make one from a legacy save made from a current save by
    // taking the block out
    const String path = FilePath("agssave.005");
    ASSERT_TRUE(SaveGame(path, "an older save", nullptr, kSaveCmp_GameState, false));
    const std::vector<uint8_t> save = MakeLegacyFile(ReadAllBytes(path), kSvgVersion_Current, {});
    const size_t version_pos = SavegameSource::LegacySignature.GetLength();
    const size_t fileformat_size = 5 * sizeof(int32_t);
    std::vector<uint8_t> legacy(save.begin(), save.begin() + version_pos + 4);
    SetFormatNumber(legacy, kSvgVersion_400, true);
    legacy.insert(legacy.end(), save.begin() + version_pos + 4 + fileformat_size, save.end());
    WriteAllBytes(path, legacy);

    SavegameSource src;
    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, src, desc, kSvgDesc_All);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_TRUE(src.DataFormat.IsLegacy);
    EXPECT_EQ(kSvgVersion_400, src.DataFormat.LegacyVersion);
    EXPECT_STREQ("an older save", desc.UserText.GetCStr());
    EXPECT_STREQ("Savegame Test", desc.GameTitle.GetCStr());
    EXPECT_EQ(0x5A5A1234, desc.LegacyID);
}

TEST_F(SavegameFile, RichMediaHeaderIsNotRead)
{
    // saves of engines before 3.6 on Windows Vista and later could start with a "rich media" header;
    // no 4.0 engine wrote it, so such a file is not taken for a save
    const String path = FilePath("agssave.006");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    std::vector<uint8_t> with_header((6 * sizeof(int32_t)) + 16 + (1024 * sizeof(int16_t) * 4), 0xAB);
    const std::vector<uint8_t> save = ReadAllBytes(path);
    with_header.insert(with_header.end(), save.begin(), save.end());
    WriteAllBytes(path, with_header);
    SavegameDescription desc;
    HSaveError err = OpenSavegame(path, desc, kSvgDesc_UserText);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_SignatureFailed, err->Code());
}

TEST_F(SavegameFile, SaveInAMissingDirectoryFails)
{
    HSaveError err = SaveGame(FilePath("no_such_dir/agssave.001"), "text", nullptr, kSaveCmp_GameState, false);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_FileOpenFailed, err->Code());
}
