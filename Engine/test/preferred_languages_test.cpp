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
// The player's preferred languages: a language as SDL passes it on from each system, made into the form of a game's
// text language (sys_make_language_name); the order that Linux and FreeBSD take from the environment
// (sys_make_gettext_languages); and the array that System.GetPreferredLanguages gives the script, read through SDL
// with its hint SDL_PREFERRED_LOCALES in the place of the system's languages, so that it is the same on every machine.
// Not tested: SDL's reading of each system, the reading of the environment itself.
//
//=============================================================================
#include <string>
#include <vector>

#include <SDL.h>

#include "game/system.h"
#include "gtest/gtest.h"
#include "platform/base/sys_main.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/dynobj/managed_object_pool.h"
#include "util/string.h"

using namespace AGS::Common;

// Each system's way of naming a language, as SDL passes it on
TEST(PreferredLanguages, NameHasTheFormOfAGameTextLanguage)
{
    struct Case
    {
        const char *Language;
        const char *Region;
        const char *Name;
    };
    const Case cases[] = {
        {"de", "CH", "de_CH"},      // Windows, Linux, a browser
        {"fr", nullptr, "fr"},      // macOS, a browser: a language without a region
        {"pt", "", "pt"},           // Android without a region
        {"EN", "us", "en_US"},      // no system's letter case is trusted
        {"zh", "CN", "zh_CN"},      // Windows' zh-Hans-CN, whose script SDL drops
        {"zh-Hans", "CN", "zh_CN"}, // macOS' zh-Hans-CN, the script in the language
        {"zh", "Hant", "zh_TW"},    // macOS' zh-Hant: Chinese by its script, a region of it
        {"zh-Hant", "US", "zh_TW"}, // iOS' zh-Hant-US, the device's region added
        {"zh-Hans", "US", "zh_CN"}, // ... so Traditional and Simplified stay apart
        {"zh-Hant", "HK", "zh_HK"}, // a region of the script is kept
        {"iw", "IL", "he_IL"},      // Android's withdrawn codes
        {"in", "ID", "id_ID"},
        {"ji", nullptr, "yi"},
        {"fil", "PH", "fil_PH"}, // a three-letter language
        {"yue", nullptr, "yue"},
        {"es", "419", "es_419"},     // a UN M.49 region
        {"de-CH", nullptr, "de_CH"}, // SDL_PREFERRED_LOCALES with a hyphen
        {"sr-Latn-RS", nullptr, "sr_RS"},
        {"de-u-co-phonebk", nullptr, "de"}, // an extension's subtags are no region
        {"en", "US.UTF-8", "en_US"},        // a POSIX name in SDL_PREFERRED_LOCALES
        {"ca", "ES@valencia", "ca_ES"},
        {"en", "USA", "en"},    // three letters are no region
        {"POSIX", nullptr, ""}, // Linux
        {"C", nullptr, ""},
        {"", nullptr, ""},
        {"e1", nullptr, ""},
        {"\xC3\xA9n", nullptr, ""}, // not ASCII
    };
    for (const Case &c : cases)
    {
        EXPECT_STREQ(c.Name, sys_make_language_name(c.Language, c.Region).GetCStr())
            << c.Language << ", " << (c.Region ? c.Region : "nullptr");
    }
}

// Linux and FreeBSD: the environment in gettext's order, LANGUAGE first, then the locale that LC_ALL, LC_MESSAGES or
// LANG names, the first set
TEST(PreferredLanguages, UnixEnvironmentInGettextsOrder)
{
    using Names = std::vector<String>;
    // KDE with the language French and the formats of the United States
    EXPECT_EQ((Names{"fr", "en_US"}), sys_make_gettext_languages("fr:en_US", nullptr, nullptr, "en_US.UTF-8"));
    EXPECT_EQ((Names{"de_DE", "de"}), sys_make_gettext_languages("de_DE:de", nullptr, nullptr, "de_DE.UTF-8"));
    EXPECT_EQ((Names{"de_DE"}), sys_make_gettext_languages(nullptr, "de_DE.UTF-8", "it_IT.UTF-8", "en_US.UTF-8"));
    EXPECT_EQ((Names{"it_IT"}), sys_make_gettext_languages("", "", "it_IT.UTF-8", "en_US.UTF-8"));
    // the "C" locale, as none, ignores LANGUAGE
    EXPECT_TRUE(sys_make_gettext_languages("fr", nullptr, nullptr, "C.UTF-8").empty());
    EXPECT_TRUE(sys_make_gettext_languages("fr", "POSIX", nullptr, "en_US").empty());
    EXPECT_TRUE(sys_make_gettext_languages("fr", nullptr, nullptr, nullptr).empty());
}

#if SDL_VERSION_ATLEAST(2, 0, 14)

// Sets SDL_PREFERRED_LOCALES for a test, over the environment's, and takes it away after it; empties the managed pool,
// which holds the script's arrays and strings
class PreferredLanguagesFromSDL : public ::testing::Test
{
protected:
    void TearDown() override
    {
        SetLocales(nullptr);
        pool.Reset();
    }

    static void SetLocales(const char *csv)
    {
        SDL_SetHintWithPriority(SDL_HINT_PREFERRED_LOCALES, csv, SDL_HINT_OVERRIDE);
    }

    // The strings of the array that System.GetPreferredLanguages gives the script
    static std::vector<std::string> ScriptLanguages()
    {
        std::vector<void *> items;
        EXPECT_TRUE(DynamicArrayHelpers::ResolvePointerArray(System_GetPreferredLanguages(), items));
        std::vector<std::string> languages;
        for (const void *item : items)
            languages.emplace_back(static_cast<const char *>(item));
        return languages;
    }
};

// The player's order, each language once, what is no language left out
TEST_F(PreferredLanguagesFromSDL, ScriptGetsThePlayersOrderEachOnce)
{
    SetLocales("de-CH, fr_FR,de_CH,POSIX,en");
    EXPECT_EQ((std::vector<std::string>{"de_CH", "fr_FR", "en"}), ScriptLanguages());
    EXPECT_EQ((std::vector<String>{"de_CH", "fr_FR", "en"}), sys_get_preferred_languages());
}

// No language from the system is an empty array, not a null one, so that a script can read its Length
TEST_F(PreferredLanguagesFromSDL, NoneIsAnEmptyArray)
{
    SetLocales("");
    void *languages = System_GetPreferredLanguages();
    ASSERT_NE(nullptr, languages);
    EXPECT_EQ(0u, CCDynamicArray::GetHeader(languages).ElemCount);
    SetLocales("C,POSIX");
    EXPECT_TRUE(ScriptLanguages().empty());
}

#endif // SDL_VERSION_ATLEAST(2, 0, 14)
