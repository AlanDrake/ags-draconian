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
// stream at the blocks, which then restore the game state. Files that are not
// saves of this engine, or saves of unsupported revisions, are refused. The
// files are written to a temporary directory.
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

    // Sets the revision, the number that follows the signature
    static void SetFormatNumber(std::vector<uint8_t> &bytes, int32_t number)
    {
        SetInt32(bytes, SavegameSource::Signature.GetLength(), number);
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

// A description with numbers that only a damaged save holds (found by the save reader's fuzz target, PLAN.md 5.13): a
// screenshot of a size or depth that no bitmap has is none (the reader asked for its allocation, whose exception ended
// the engine), a game data version outside the versions is kept as the number it is (the enum has a fixed type, so the number is one of its values), a user text of a negative length is empty (its buffer
// wrapped around); the rest of the description is read, and the stream is left at the game data
TEST_F(SavegameFile, DamagedDescriptionNumbersAreReadSafely)
{
    const String path = FilePath("agssave.002");
    const auto screenshot = MakeScreenshot();
    ASSERT_TRUE(SaveGame(path, "Before the boss", screenshot.get(), kSaveCmp_GameState, false));
    const std::vector<uint8_t> saved = ReadAllBytes(path);
    SavegameDescription desc;
    ASSERT_TRUE(OpenSavegame(path, desc, kSvgDesc_FileFormat));
    // the environment info: its size, five strings, then the game data version
    size_t version_pos = static_cast<size_t>(desc.Format.EnvInfoOffset) + sizeof(int32_t);
    for (int i = 0; i < 5; ++i)
        version_pos += sizeof(int32_t) + static_cast<size_t>(Int32At(saved, version_pos));
    // the user description: the text, then the image's flags, then its width, height and depth
    const size_t text_pos = static_cast<size_t>(desc.Format.UserDescOffset);
    const size_t image_pos = text_pos + sizeof(int32_t) + static_cast<size_t>(Int32At(saved, text_pos));
    const size_t width_pos = image_pos + sizeof(int32_t);
    ASSERT_EQ(screenshot->GetWidth(), Int32At(saved, width_pos));

    const struct
    {
        const char *What;
        size_t Pos;
        int32_t Value;
    } damages[] = {{"negative width", width_pos, -5},
                   {"zero height", width_pos + 4, 0},
                   {"no such depth", width_pos + 8, 7},
                   {"too many pixels", width_pos, 0x7FFFFFFF}};
    for (const auto &damage : damages)
    {
        SCOPED_TRACE(damage.What);
        std::vector<uint8_t> bytes = saved;
        SetInt32(bytes, damage.Pos, damage.Value);
        SetInt32(bytes, version_pos, 1232076800);
        WriteAllBytes(path, bytes);
        SavegameSource src;
        SavegameDescription damaged;
        HSaveError err = OpenSavegame(path, src, damaged, kSvgDesc_All);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ(nullptr, damaged.UserImage.get());
        EXPECT_EQ(1232076800, static_cast<int>(damaged.MainDataVersion));
        EXPECT_STREQ("Before the boss", damaged.UserText.GetCStr());
        EXPECT_STREQ("test.ags", damaged.MainDataFilename.GetCStr());
        ASSERT_TRUE(src.InputStream);
        EXPECT_EQ(damaged.Format.GameDataOffset, src.InputStream->GetPosition());
    }

    std::vector<uint8_t> bytes = saved;
    SetInt32(bytes, text_pos, -1);
    WriteAllBytes(path, bytes);
    SavegameDescription damaged;
    HSaveError err = OpenSavegame(path, damaged, kSvgDesc_All);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_STREQ("", damaged.UserText.GetCStr());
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

// A save of a revision above the engine's is refused, and the message names the engine that wrote it, which the header
// holds
TEST_F(SavegameFile, SaveNewerThanTheEngineIsRefused)
{
    const String path = FilePath("agssave.004");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    std::vector<uint8_t> bytes = ReadAllBytes(path);
    SetFormatNumber(bytes, kSaveRev_Current + 1);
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
}

// A save of a revision below kSaveRev_LowestSupported (the revisions 1 to 4, which development builds wrote; revision 3
// holds the "GUI" block as bytes, revision 4 the scale as a percent) is refused when it is opened, for a restore and a prescan alike, and the message names
// the engine that wrote it and the revisions this one reads
TEST_F(SavegameFile, SaveOfARevisionBelowTheLowestSupportedIsRefused)
{
    const String path = FilePath("agssave.009");
    ASSERT_TRUE(SaveGame(path, "text", nullptr, kSaveCmp_GameState, false));
    std::vector<uint8_t> bytes = ReadAllBytes(path);
    for (int32_t revision : {static_cast<int32_t>(kSaveRev_GuiRecords), static_cast<int32_t>(kSaveRev_RoomRecords),
                             static_cast<int32_t>(kSaveRev_ListNames), static_cast<int32_t>(kSaveRev_First)})
    {
        SetFormatNumber(bytes, revision);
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

// A file with upstream's signature (a save of an AGS 4.0 engine, or of this fork before its own format) is refused with
// an error of its own, whatever follows the signature: when it is opened, as a restore and a prescan open it, and when
// its description is read, as a save list reads it
TEST_F(SavegameFile, UpstreamSaveIsRefused)
{
    const String path = FilePath("agssave.010");
    const std::string signature = "Adventure Game Studio saved game v2";
    ASSERT_STREQ(signature.c_str(), SavegameSource::UpstreamSignature.GetCStr());
    // the signature alone; with a 4.0 save's format number (4000018) and bytes that are no header after it
    const std::vector<std::vector<uint8_t>> tails = {{}, {0x12, 0x09, 0x3D, 0x00, 0xFF, 0xFE, 0x01, 0x00}};
    for (const std::vector<uint8_t> &tail : tails)
    {
        SCOPED_TRACE(testing::Message() << tail.size() << " bytes after the signature");
        std::vector<uint8_t> bytes(signature.begin(), signature.end());
        bytes.insert(bytes.end(), tail.begin(), tail.end());
        WriteAllBytes(path, bytes);

        SavegameSource src;
        SavegameDescription desc;
        HSaveError err = OpenSavegame(path, src, desc, kSvgDesc_All);
        ASSERT_FALSE(err);
        EXPECT_EQ(kSvgErr_OtherEngineFormat, err->Code());
        EXPECT_NE(std::string::npos,
                  std::string(err->FullMessage().GetCStr())
                      .find("Saved by another engine or by an earlier version of this one, which this engine does "
                            "not load."))
            << err->FullMessage().GetCStr();
        EXPECT_FALSE(src.InputStream);

        SavegameDescription text_only;
        err = ReadSaveDescription(path, text_only, kSvgDesc_UserText);
        ASSERT_FALSE(err);
        EXPECT_EQ(kSvgErr_OtherEngineFormat, err->Code());
        EXPECT_TRUE(text_only.UserText.IsEmpty());
    }
}

// The restore of such a file is refused with that error before anything of the game changes
TEST_F(SavegameFile, RestoreOfAnUpstreamSaveIsRefused)
{
    Game &game = Game::Current();
    const String path = FilePath("agssave.011");
    const std::string signature = SavegameSource::UpstreamSignature.GetCStr();
    std::vector<uint8_t> bytes(signature.begin(), signature.end());
    bytes.insert(bytes.end(), {0x12, 0x09, 0x3D, 0x00});
    WriteAllBytes(path, bytes);
    game.Play.MessageTimeLeft = 77;
    HSaveError err = RestoreSavegame(path, kSaveCmp_All);
    ASSERT_FALSE(err);
    EXPECT_EQ(kSvgErr_OtherEngineFormat, err->Code());
    EXPECT_EQ(77, game.Play.MessageTimeLeft);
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
