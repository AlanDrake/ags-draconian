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
// The graphics driver a configuration asks for: Direct3D 11 is the default on Windows, and the name of the deleted
// Direct3D 9 driver in an acsetup.cfg or on the command line is read as Direct3D 11 (C6).
//
//=============================================================================
#include "gfx/gfx_driver_factory.h"
#include "gtest/gtest.h"
#include "main/config.h"
#include "platform/platform.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

String DriverReadFrom(const char *driver)
{
    EngineConfig setup;
    config_defaults(setup);
    ConfigTree cfg;
    cfg["graphics"]["driver"] = driver;
    load_common_config(cfg, setup);
    return setup.Display.DriverID;
}

} // namespace

TEST(EngineConfig, DefaultGraphicsDriver)
{
    EngineConfig setup;
    config_defaults(setup);
#if AGS_PLATFORM_OS_WINDOWS
    EXPECT_STREQ("D3D11", setup.Display.DriverID.GetCStr());
#else
    EXPECT_STREQ("OGL", setup.Display.DriverID.GetCStr());
#endif
}

TEST(EngineConfig, D3D9IsReadAsD3D11)
{
    EXPECT_STREQ("D3D11", DriverReadFrom("D3D9").GetCStr());
    EXPECT_STREQ("D3D11", DriverReadFrom("d3d9").GetCStr());
    EXPECT_STREQ("D3D11", DriverReadFrom("D3D11").GetCStr());
    EXPECT_STREQ("OGL", DriverReadFrom("OGL").GetCStr());
    EXPECT_STREQ("Software", DriverReadFrom("Software").GetCStr());
}

TEST(EngineConfig, DriversInTheOrderTheyAreTried)
{
    StringV ids;
    GetGfxDriverFactoryNames(ids);
#if AGS_PLATFORM_OS_WINDOWS
    const StringV expected = {"D3D11", "OGL", "Software"};
#else
    const StringV expected = {"OGL", "Software"};
#endif
    ASSERT_EQ(expected.size(), ids.size());
    for (size_t i = 0; i < ids.size(); ++i)
        EXPECT_STREQ(expected[i].GetCStr(), ids[i].GetCStr()) << i;
}
