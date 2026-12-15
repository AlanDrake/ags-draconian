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
#include <atomic>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "agsn_test_util.h"
#include "gtest/gtest.h"

using AgsnTest::ArgbOf;
using AgsnTest::Image;

extern "C" int CountHeaderFunctionsInC(void);

TEST(EditorNative, HeaderIsC)
{
    EXPECT_EQ(CountHeaderFunctionsInC(), 36);
}

TEST(EditorNative, Versions)
{
    EXPECT_EQ(agsn_api_version(), AGSN_API_VERSION);
    EXPECT_STREQ(agsn_last_error(), "");
    const char *version = agsn_ags_version();
    ASSERT_NE(version, nullptr);
    EXPECT_EQ(std::strncmp(version, "4.", 2), 0) << version;
}

TEST(EditorNative, ErrorLastsUntilTheThreadsNextCall)
{
    EXPECT_EQ(agsn_image_get_info(nullptr, nullptr), AGSN_E_INVALID_ARG);
    const std::string error = agsn_last_error();
    EXPECT_FALSE(error.empty());
    // Asking for it again changes nothing
    EXPECT_EQ(error, agsn_last_error());
    // Another thread has its own
    std::string other_thread_error = "unset";
    std::thread([&] { other_thread_error = agsn_last_error(); }).join();
    EXPECT_EQ(other_thread_error, "");
    EXPECT_EQ(error, agsn_last_error());
    // The next call that succeeds clears it
    EXPECT_EQ(agsn_api_version(), AGSN_API_VERSION);
    EXPECT_STREQ(agsn_last_error(), "");
}

TEST(EditorNative, ExceptionsBecomeErrors)
{
    EXPECT_EQ(agsn_test_throw(1), AGSN_E_INTERNAL);
    EXPECT_NE(std::string(agsn_last_error()).find("a test of the guard"), std::string::npos) << agsn_last_error();
    EXPECT_EQ(agsn_test_throw(2), AGSN_E_INTERNAL);
    EXPECT_STREQ(agsn_last_error(), "Out of memory.");
    EXPECT_EQ(agsn_test_throw(3), AGSN_E_INTERNAL);
    EXPECT_STREQ(agsn_last_error(), "Internal error: an unknown exception.");
    // Common's quit() throws in the library
    EXPECT_EQ(agsn_test_throw(4), AGSN_E_INTERNAL);
    EXPECT_STREQ(agsn_last_error(), "a test of quit()");
    EXPECT_EQ(agsn_test_throw(0), AGSN_E_INVALID_ARG);
    EXPECT_STREQ(agsn_last_error(), "Unknown kind 0.");
    // The lock was released each time: another thread gets it
    int version = 0;
    std::thread([&] { version = agsn_api_version(); }).join();
    EXPECT_EQ(version, AGSN_API_VERSION);
}

// Threads that call at once get the results of calls made one after another
TEST(EditorNative, ThreadsCallAtOnce)
{
    static constexpr int kThreads = 4;
    static constexpr int kRounds = 200;
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t)
    {
        threads.emplace_back(
            [t, &failures]
            {
                for (int round = 0; round < kRounds; ++round)
                {
                    // An 8-bit image, converted for a 32-bit game: index 0 transparent, the others the palette's
                    const uint8_t pixels[4] = {0, 1, static_cast<uint8_t>(t + 2), 1};
                    agsn_rgba palette[256] = {};
                    palette[1] = {10, 20, 30, 255};
                    palette[t + 2] = {static_cast<uint8_t>(t * 40), 50, static_cast<uint8_t>(round % 200), 255};
                    Image source(agsn_image_create(2, 2, AGSN_PXFMT_INDEXED8, pixels, 2, palette, 256));
                    agsn_sprite_import options{32, 0, AGSN_TRANSPARENCY_PALETTE_INDEX0, 0, 0, 0, 0};
                    Image converted(agsn_sprite_convert(source.get(), &options, nullptr, nullptr, nullptr));
                    if (!converted || agsn_last_error()[0] != 0)
                    {
                        ++failures;
                        continue;
                    }
                    const std::vector<uint32_t> argb = ArgbOf(converted.get());
                    const uint32_t expected_t = 0xFF000000u | (static_cast<uint32_t>(t * 40) << 16) | (50u << 8) |
                                                static_cast<uint32_t>(round % 200);
                    if (argb.size() != 4 || (argb[0] >> 24) != 0 || argb[1] != 0xFF0A141Eu || argb[2] != expected_t ||
                        argb[3] != 0xFF0A141Eu)
                        ++failures;
                    // and an error of this thread's own
                    if (agsn_image_get_info(nullptr, nullptr) != AGSN_E_INVALID_ARG ||
                        std::strcmp(agsn_last_error(), "No image.") != 0)
                        ++failures;
                }
            });
    }
    for (auto &thread : threads)
        thread.join();
    EXPECT_EQ(failures.load(), 0);
}

// Every function given nothing, or values out of range, answers with an error: none crashes
TEST(EditorNative, RubbishArgumentsAreErrors)
{
    const uint8_t pixel[4] = {};
    agsn_image_info image_info{};
    agsn_sprite_info sprite_info{};
    agsn_rgba palette[256] = {};
    uint8_t buffer[16] = {};

    EXPECT_EQ(agsn_test_throw(-1), AGSN_E_INVALID_ARG);

    EXPECT_EQ(agsn_image_load(nullptr), nullptr);
    EXPECT_EQ(agsn_image_load(""), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, AGSN_PXFMT_INDEXED8, nullptr, 1, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(0, 1, AGSN_PXFMT_INDEXED8, pixel, 1, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(1, -1, AGSN_PXFMT_INDEXED8, pixel, 1, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(-5, -5, AGSN_PXFMT_INDEXED8, pixel, 1, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, 0, pixel, 4, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, 99, pixel, 4, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, -3, pixel, 4, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, AGSN_PXFMT_A8R8G8B8, pixel, 3, nullptr, 0), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, AGSN_PXFMT_INDEXED8, pixel, 1, nullptr, 1), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, AGSN_PXFMT_INDEXED8, pixel, 1, palette, 257), nullptr);
    EXPECT_EQ(agsn_image_create(1, 1, AGSN_PXFMT_INDEXED8, pixel, 1, palette, -1), nullptr);
    EXPECT_EQ(agsn_image_create(0x7FFFFFFF, 0x7FFFFFFF, AGSN_PXFMT_A8R8G8B8, pixel, 4, nullptr, 0), nullptr);
    agsn_image_free(nullptr);
    EXPECT_EQ(agsn_image_get_info(nullptr, &image_info), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_copy_pixels(nullptr, buffer, sizeof(buffer), 4), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_copy_palette(nullptr, palette), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_copy_argb(nullptr, nullptr, buffer, sizeof(buffer), 4), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_save(nullptr, 1, 1, AGSN_PXFMT_A8R8G8B8, pixel, 4, nullptr, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_save("a.png", 1, 1, AGSN_PXFMT_A8R8G8B8, nullptr, 4, nullptr, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_save("a.png", -1, 1, AGSN_PXFMT_A8R8G8B8, pixel, 4, nullptr, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_save("a.png", 1, 1, 42, pixel, 4, nullptr, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_image_save("a.png", 1, 1, AGSN_PXFMT_INDEXED8, pixel, 1, nullptr, 0), AGSN_E_INVALID_ARG);

    EXPECT_EQ(agsn_spritefile_open(nullptr, nullptr), nullptr);
    agsn_spritefile_close(nullptr);
    EXPECT_EQ(agsn_spritefile_get_topmost(nullptr), AGSN_E_INVALID_ARG);
    EXPECT_STRNE(agsn_last_error(), "");
    EXPECT_EQ(agsn_spritefile_get_count(nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritefile_get_store_flags(nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritefile_get_compression(nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritefile_get_info(nullptr, 0, &sprite_info), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritefile_load(nullptr, 0), nullptr);
    EXPECT_EQ(agsn_spritewriter_create(nullptr, 0, 0), nullptr);
    EXPECT_EQ(agsn_spritewriter_write_image(nullptr, 1, 1, AGSN_PXFMT_INDEXED8, pixel, 1), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_write_empty(nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_copy_from(nullptr, nullptr, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_spritewriter_finish(nullptr, nullptr), AGSN_E_INVALID_ARG);
    agsn_spritewriter_free(nullptr);

    agsn_sprite_import options{32, 0, 0, 0, 0, 0, 0};
    EXPECT_EQ(agsn_sprite_convert(nullptr, &options, nullptr, nullptr, nullptr), nullptr);
    Image image(agsn_image_create(1, 1, AGSN_PXFMT_INDEXED8, pixel, 1, nullptr, 0));
    ASSERT_TRUE(image);
    EXPECT_EQ(agsn_sprite_convert(image.get(), nullptr, nullptr, nullptr, nullptr), nullptr);

    // A call with good arguments works after all of them
    EXPECT_EQ(agsn_image_get_info(image.get(), &image_info), AGSN_OK);
    EXPECT_STREQ(agsn_last_error(), "");
}
