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
#include <string>

#include "data/game_utils.h"
#include "gtest/gtest.h"
#include "util/ini_util.h"
#include "util/string.h"

using AGS::Common::ConfigTree;
using AGS::Common::String;
namespace DataUtil = AGS::DataUtil;

static String ConfigValue(const DataUtil::RuntimeSetup &setup, const char *section, const char *key)
{
    ConfigTree cfg;
    DataUtil::WriteConfig(setup, nullptr, cfg);
    return cfg[section][key];
}

// The engine's names of the graphics drivers (GetGfxDriverFactory), as the editor writes them; a project of the
// deleted Direct3D 9 driver gets Direct3D 11
TEST(GameUtils, ConfigGraphicsDriver)
{
    DataUtil::RuntimeSetup setup;
    setup.GraphicsDriver = "Software";
    EXPECT_STREQ("Software", ConfigValue(setup, "graphics", "driver").GetCStr());
    setup.GraphicsDriver = "D3D9";
    EXPECT_STREQ("D3D11", ConfigValue(setup, "graphics", "driver").GetCStr());
    setup.GraphicsDriver = "D3D11";
    EXPECT_STREQ("D3D11", ConfigValue(setup, "graphics", "driver").GetCStr());
    setup.GraphicsDriver = "OpenGL";
    EXPECT_STREQ("OGL", ConfigValue(setup, "graphics", "driver").GetCStr());
    setup.GraphicsDriver = "Unknown";
    EXPECT_STREQ("", ConfigValue(setup, "graphics", "driver").GetCStr());
}

// A build target's own driver goes over the project's (agfexport game-cfg --gfx-driver): one of the engine's
// names only; another name leaves the config as it was
TEST(GameUtils, ConfigGraphicsDriverOfATarget)
{
    DataUtil::RuntimeSetup setup;
    setup.GraphicsDriver = "D3D11";
    ConfigTree cfg;
    DataUtil::WriteConfig(setup, nullptr, cfg);
    for (const char *driver : {"OGL", "Software", "D3D11"})
    {
        EXPECT_TRUE(DataUtil::SetGfxDriverConfig(cfg, driver));
        EXPECT_STREQ(driver, cfg["graphics"]["driver"].GetCStr());
    }
    for (const char *driver : {"OpenGL", "D3D9", "ogl", ""})
    {
        EXPECT_FALSE(DataUtil::SetGfxDriverConfig(cfg, driver));
        EXPECT_STREQ("D3D11", cfg["graphics"]["driver"].GetCStr());
    }
}

// The mouse speed keeps its fraction, as the editor's float.ToString() writes it
TEST(GameUtils, ConfigMouseSpeed)
{
    DataUtil::RuntimeSetup setup;
    setup.MouseSpeed = 1.f;
    EXPECT_STREQ("1", ConfigValue(setup, "mouse", "speed").GetCStr());
    setup.MouseSpeed = 1.5f;
    EXPECT_STREQ("1.5", ConfigValue(setup, "mouse", "speed").GetCStr());
    setup.MouseSpeed = 0.35f;
    EXPECT_STREQ("0.35", ConfigValue(setup, "mouse", "speed").GetCStr());
    setup.MouseSpeed = 10.f;
    EXPECT_STREQ("10", ConfigValue(setup, "mouse", "speed").GetCStr());
}

// show_fps is for the developer: only a debug build has it
TEST(GameUtils, ConfigShowFpsOnlyInDebugMode)
{
    DataUtil::RuntimeSetup setup;
    setup.ShowFPS = true;
    DataUtil::GameSettings settings{};
    settings.DebugMode = false;
    ConfigTree release_cfg;
    DataUtil::WriteConfig(setup, &settings, release_cfg);
    EXPECT_EQ(0u, release_cfg["misc"].count("show_fps"));
    settings.DebugMode = true;
    ConfigTree debug_cfg;
    DataUtil::WriteConfig(setup, &settings, debug_cfg);
    EXPECT_STREQ("1", debug_cfg["misc"]["show_fps"].GetCStr());
}

// A tool's --build-debug or --build-release wins over the project's DebugMode; release wins over
// debug, as in agsbuild
TEST(GameUtils, BuildModeOfCommandLineWinsOverProject)
{
    for (const bool project_debug : {false, true})
    {
        DataUtil::GameSettings settings{};
        const auto mode = [&settings, project_debug](bool build_debug, bool build_release)
        {
            settings.DebugMode = project_debug;
            DataUtil::ApplyBuildMode(settings, build_debug, build_release);
            return settings.DebugMode;
        };
        EXPECT_EQ(project_debug, mode(false, false));
        EXPECT_TRUE(mode(true, false));
        EXPECT_FALSE(mode(false, true));
        EXPECT_FALSE(mode(true, true));
    }
}

// A release build cannot leave out the room the player starts in; other characters may start in a
// debug-only room
TEST(GameUtils, PlayerMustNotStartInDebugOnlyRoomOfReleaseBuild)
{
    DataUtil::GameData game;
    game.Rooms = {{1, "Hall", false}, {2, "Test room", true}};
    game.Characters.resize(2);
    game.Characters[0].ID = 0;
    game.Characters[0].ScriptName = "cTester";
    game.Characters[0].StartingRoom = 2;
    game.Characters[1].ID = 1;
    game.Characters[1].ScriptName = "cHero";
    game.Characters[1].StartingRoom = 1;
    game.PlayerCharacter = 1;
    game.Settings.DebugMode = false;
    EXPECT_TRUE(DataUtil::CheckPlayerRoomInBuild(game));

    game.PlayerCharacter = 0;
    const AGS::Common::HError err = DataUtil::CheckPlayerRoomInBuild(game);
    ASSERT_FALSE(err);
    EXPECT_NE(std::string::npos, std::string(err->FullMessage().GetCStr()).find("cTester"));
    game.Settings.DebugMode = true;
    EXPECT_TRUE(DataUtil::CheckPlayerRoomInBuild(game));
}
