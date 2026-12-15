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
// The game's setup and its fonts. The WFN font is the editor's default one (AGSN_TEST_WFN); a TTF font is taken from
// the system where it has one, and the cases that need it are skipped elsewhere.
//
//=============================================================================
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "agsn_test_util.h"
#include "gtest/gtest.h"

using AgsnTest::ArgbOf;
using AgsnTest::Image;
using AgsnTest::ReadBytes;
using AgsnTest::TempFile;
using AgsnTest::WriteBytes;

namespace
{

const char *const kTtfCandidates[] = {"C:/Windows/Fonts/arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                      "/Library/Fonts/Arial.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf"};

// The test's palette: index i is (i, 2 * i, 3 * i), but 0 black and 15 white, 8 grey
void MakePalette(agsn_rgba *palette)
{
    for (int i = 0; i < 256; ++i)
        palette[i] = {static_cast<uint8_t>(i), static_cast<uint8_t>(2 * i), static_cast<uint8_t>(3 * i), 255};
    palette[0] = {0, 0, 0, 255};
    palette[8] = {85, 85, 85, 255};
    palette[15] = {255, 255, 255, 255};
}

agsn_font_info WfnInfo()
{
    agsn_font_info info{};
    info.size_multiplier = 1;
    return info;
}

agsn_font_info TtfInfo(int size)
{
    agsn_font_info info{};
    info.point_size = size;
    info.size_multiplier = 1;
    return info;
}

// A font file of the working folder, copied from elsewhere, deleted when the test ends
class FontFile
{
public:
    FontFile(const std::string &name, const char *from) : _file(name)
    {
        _copied = (from != nullptr) && !ReadBytes(from).empty();
        if (_copied)
            WriteBytes(_file.Path(), ReadBytes(from));
    }
    bool Copied() const { return _copied; }
    // The name the library finds it by, in the project folder "."
    std::string Name() const { return std::string(_file.Path()); }

private:
    TempFile _file;
    bool _copied = false;
};

// The TTF file of AGSN_TEST_TTF, or the first of the candidates that the system has
const char *FindTtf()
{
    if (const char *chosen = std::getenv("AGSN_TEST_TTF"))
        return chosen;
    for (const char *path : kTtfCandidates)
    {
        if (!ReadBytes(path).empty())
            return path;
    }
    return nullptr;
}

int SetUpGame(int depth, int antialias = 1)
{
    agsn_rgba palette[256];
    MakePalette(palette);
    return agsn_game_setup(".", depth, antialias, 1, palette);
}

// Writes the image as a PNG into the folder of AGSN_DUMP_DIR, if it is set, to compare the drawings of two systems
void Dump(const agsn_image *image, const std::string &name)
{
    const char *dir = std::getenv("AGSN_DUMP_DIR");
    if (!dir || !image)
        return;
    agsn_image_info info{};
    agsn_image_get_info(image, &info);
    const std::vector<uint32_t> argb = ArgbOf(image);
    const std::string path = std::string(dir) + "/" + name + ".png";
    agsn_image_save(path.c_str(), info.width, info.height, AGSN_PXFMT_A8R8G8B8,
                    reinterpret_cast<const uint8_t *>(argb.data()), static_cast<size_t>(info.width) * 4, nullptr, 0);
}

uint32_t Argb(const agsn_rgba &c)
{
    return 0xFF000000u | (uint32_t{c.r} << 16) | (uint32_t{c.g} << 8) | c.b;
}

} // namespace

TEST(EditorNativeGame, SetupErrors)
{
    EXPECT_EQ(agsn_game_setup(nullptr, 32, 1, 1, nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_game_setup(".", 24, 1, 1, nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_game_setup("agsn_test_no_such_folder", 32, 1, 1, nullptr), AGSN_E_IO);
    EXPECT_NE(std::string(agsn_last_error()).find("does not exist"), std::string::npos) << agsn_last_error();
    EXPECT_EQ(agsn_game_setup(".", 32, 1, 1, nullptr), AGSN_OK) << agsn_last_error();
}

TEST(EditorNativeFont, WfnMetricsAndCodes)
{
    FontFile wfn("metrics.wfn", AGSN_TEST_WFN);
    ASSERT_TRUE(wfn.Copied());
    ASSERT_EQ(SetUpGame(32), AGSN_OK);
    const agsn_font_info info = WfnInfo();
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &info, 0), AGSN_OK) << agsn_last_error();
    agsn_font_metrics metrics{};
    ASSERT_EQ(agsn_font_get_metrics(0, &metrics), AGSN_OK);
    EXPECT_EQ(metrics.is_bitmap_font, 1);
    EXPECT_EQ(metrics.topmost_char, 127);
    EXPECT_EQ(metrics.real_height, 9);
    EXPECT_EQ(metrics.bbox_width, 9);
    EXPECT_EQ(metrics.bbox_height, 9);
    EXPECT_LT(std::strlen(metrics.name), sizeof(metrics.name));

    int32_t count = -1;
    ASSERT_EQ(agsn_font_get_char_codes(0, nullptr, 0, &count), AGSN_OK);
    EXPECT_GT(count, 32);
    std::vector<int32_t> codes(count);
    int32_t small = 0;
    EXPECT_EQ(agsn_font_get_char_codes(0, codes.data(), count - 1, &small), AGSN_E_BUFFER_TOO_SMALL);
    EXPECT_EQ(small, count);
    ASSERT_EQ(agsn_font_get_char_codes(0, codes.data(), count, &count), AGSN_OK);
    EXPECT_EQ(std::set<int32_t>(codes.begin(), codes.end()).size(), codes.size());

    // The same file at twice the size
    agsn_font_info doubled = WfnInfo();
    doubled.size_multiplier = 2;
    ASSERT_EQ(agsn_font_set(1, wfn.Name().c_str(), &doubled, 0), AGSN_OK) << agsn_last_error();
    ASSERT_EQ(agsn_font_get_metrics(1, &metrics), AGSN_OK);
    EXPECT_EQ(metrics.real_height, 18);
}

// In an 8-bit game the table and the text are the palette's colors 15 and 0 (the outline 8), as the bridge's DC
// shows them; opaque
TEST(EditorNativeFont, DrawIn8BitGame)
{
    FontFile wfn("draw8.wfn", AGSN_TEST_WFN);
    ASSERT_EQ(SetUpGame(8), AGSN_OK);
    const agsn_font_info info = WfnInfo();
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &info, 0), AGSN_OK) << agsn_last_error();
    agsn_rgba palette[256];
    MakePalette(palette);

    const agsn_font_table table{0, 0, 12, 12, 1, 1, 16, 8, 0, 0};
    Image image(agsn_font_draw_table(0, &table));
    ASSERT_TRUE(image) << agsn_last_error();
    agsn_image_info info_out{};
    agsn_image_get_info(image.get(), &info_out);
    EXPECT_EQ(info_out.width, 16 * 13 + 1);
    EXPECT_EQ(info_out.height, 8 * 13 + 1);
    const std::vector<uint32_t> pixels = ArgbOf(image.get());
    std::set<uint32_t> colors(pixels.begin(), pixels.end());
    EXPECT_EQ(colors, (std::set<uint32_t>{Argb(palette[0]), Argb(palette[15])}));
    Dump(image.get(), "wfn-table-8");

    // An outline font set: the outline is color 8
    agsn_font_info outlined = WfnInfo();
    outlined.outline_style = AGSN_FONT_OUTLINE_AUTOMATIC;
    outlined.auto_outline_thickness = 1;
    ASSERT_EQ(agsn_font_set(1, wfn.Name().c_str(), &outlined, 0), AGSN_OK) << agsn_last_error();
    const agsn_font_text layout{200, 40, 2, 2, 190, 0, 1};
    Image text(agsn_font_draw_text(1, "Hello\r\nworld", &layout));
    ASSERT_TRUE(text) << agsn_last_error();
    const std::vector<uint32_t> text_pixels = ArgbOf(text.get());
    colors = std::set<uint32_t>(text_pixels.begin(), text_pixels.end());
    EXPECT_EQ(colors, (std::set<uint32_t>{Argb(palette[0]), Argb(palette[8]), Argb(palette[15])}));
    Dump(text.get(), "wfn-text-8");
}

TEST(EditorNativeFont, DrawIn32BitGame)
{
    FontFile wfn("draw32.wfn", AGSN_TEST_WFN);
    ASSERT_EQ(SetUpGame(32), AGSN_OK);
    const agsn_font_info info = WfnInfo();
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &info, 0), AGSN_OK) << agsn_last_error();
    const agsn_font_table table{0, 0, 12, 12, 1, 1, 8, 4, 32, 1};
    Image image(agsn_font_draw_table(0, &table));
    ASSERT_TRUE(image) << agsn_last_error();
    Dump(image.get(), "wfn-table-valid-32");
    // a WFN text is drawn in 32 bits: white on black
    const agsn_font_text layout{200, 40, 2, 2, 190, 1, 0};
    Image text(agsn_font_draw_text(0, "Hello, world", &layout));
    ASSERT_TRUE(text) << agsn_last_error();
    const std::vector<uint32_t> pixels = ArgbOf(text.get());
    const std::set<uint32_t> colors(pixels.begin(), pixels.end());
    EXPECT_EQ(colors, (std::set<uint32_t>{0xFF000000u, 0xFFFFFFFFu}));
    Dump(text.get(), "wfn-text-rtl-32");
    // bad UTF-8 draws, as the engine draws it
    Image bad(agsn_font_draw_text(0, "a\xC3(\xFF\xFE b \xE2\x82", &layout));
    EXPECT_TRUE(bad) << agsn_last_error();
}

TEST(EditorNativeFont, Ttf)
{
    const char *ttf_path = FindTtf();
    if (!ttf_path)
        GTEST_SKIP() << "no TTF font on this system";
    FontFile ttf("text.ttf", ttf_path);
    FontFile wfn("outline.wfn", AGSN_TEST_WFN);
    ASSERT_EQ(SetUpGame(32), AGSN_OK);
    const agsn_font_info wfn_info = WfnInfo();
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &wfn_info, 0), AGSN_OK) << agsn_last_error();
    agsn_font_info info = TtfInfo(14);
    ASSERT_EQ(agsn_font_set(1, ttf.Name().c_str(), &info, 0), AGSN_OK) << agsn_last_error();
    info.outline_style = AGSN_FONT_OUTLINE_FONT;
    info.outline_font = 0;
    ASSERT_EQ(agsn_font_set(2, ttf.Name().c_str(), &info, 0), AGSN_OK) << agsn_last_error();
    agsn_font_metrics metrics{};
    ASSERT_EQ(agsn_font_get_metrics(1, &metrics), AGSN_OK);
    EXPECT_EQ(metrics.is_bitmap_font, 0);
    EXPECT_GT(metrics.real_height, 10);
    EXPECT_NE(metrics.name[0], 0);
    int32_t size = 0;
    ASSERT_EQ(agsn_font_find_ttf_size(ttf.Name().c_str(), 20, &size), AGSN_OK) << agsn_last_error();
    EXPECT_GT(size, 10);
    EXPECT_EQ(agsn_font_find_ttf_size(wfn.Name().c_str(), 20, &size), AGSN_E_FORMAT);

    const agsn_font_text layout{300, 60, 2, 2, 290, 0, 1};
    Image text(agsn_font_draw_text(2, "Hello, world \xC3\xA9\xC3\xA8", &layout));
    ASSERT_TRUE(text) << agsn_last_error();
    // The anti-aliased text of a 32-bit game is a white box a line, as the bridge draws it (a defect of the drawing)
    Dump(text.get(), "ttf-text-outline-32");
    const agsn_font_table table{0, 0, 24, 24, 2, 2, 16, 4, 0, 1};
    Image table_image(agsn_font_draw_table(1, &table));
    ASSERT_TRUE(table_image) << agsn_last_error();
    Dump(table_image.get(), "ttf-table-valid-32");

    // In a 16-bit game the text is not anti-aliased: the glyphs in the palette's color 15, the outline in 8, on 0
    ASSERT_EQ(SetUpGame(16), AGSN_OK);
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &wfn_info, 0), AGSN_OK) << agsn_last_error();
    ASSERT_EQ(agsn_font_set(2, ttf.Name().c_str(), &info, 0), AGSN_OK) << agsn_last_error();
    Image text16(agsn_font_draw_text(2, "Hello, world \xC3\xA9\xC3\xA8", &layout));
    ASSERT_TRUE(text16) << agsn_last_error();
    agsn_rgba palette[256];
    MakePalette(palette);
    const std::vector<uint32_t> pixels = ArgbOf(text16.get());
    const std::set<uint32_t> colors(pixels.begin(), pixels.end());
    EXPECT_EQ(colors, (std::set<uint32_t>{Argb(palette[0]), Argb(palette[8]), Argb(palette[15])}));
    Dump(text16.get(), "ttf-text-outline-16");
}

TEST(EditorNativeFont, Errors)
{
    FontFile wfn("errors.wfn", AGSN_TEST_WFN);
    TempFile rubbish("rubbish.ttf");
    WriteBytes(rubbish.Path(), std::vector<uint8_t>(200, 0x5A));
    ASSERT_EQ(SetUpGame(32), AGSN_OK);
    const agsn_font_info info = WfnInfo();
    agsn_font_metrics metrics{};

    // A number that was never set
    EXPECT_EQ(agsn_font_get_metrics(3, &metrics), AGSN_E_INVALID_ARG);
    EXPECT_STREQ(agsn_last_error(), "Font 3 is not set.");
    const agsn_font_table table{0, 0, 12, 12, 1, 1, 16, 8, 0, 0};
    EXPECT_EQ(agsn_font_draw_table(3, &table), nullptr);
    EXPECT_EQ(agsn_font_unload(3), AGSN_E_INVALID_ARG);
    // A file that is missing, and one that no renderer takes
    EXPECT_EQ(agsn_font_set(0, "agsn_test_missing.wfn", &info, 0), AGSN_E_IO);
    EXPECT_NE(std::string(agsn_last_error()).find("neither"), std::string::npos) << agsn_last_error();
    EXPECT_EQ(agsn_font_get_metrics(0, &metrics), AGSN_E_INVALID_ARG);
    const agsn_font_info ttf = TtfInfo(12);
    EXPECT_EQ(agsn_font_set(1, rubbish.Path(), &ttf, 0), AGSN_E_FORMAT);
    EXPECT_NE(std::string(agsn_last_error()).find("No font renderer"), std::string::npos) << agsn_last_error();
    EXPECT_EQ(agsn_font_get_metrics(1, &metrics), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_set(1, rubbish.Path(), &ttf, 0), AGSN_E_FORMAT);
    EXPECT_EQ(agsn_font_get_metrics(1, &metrics), AGSN_E_INVALID_ARG);
    // Arguments
    EXPECT_EQ(agsn_font_set(-1, wfn.Name().c_str(), &info, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_set(1024, wfn.Name().c_str(), &info, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_set(0, nullptr, &info, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_set(0, wfn.Name().c_str(), nullptr, 0), AGSN_E_INVALID_ARG);
    agsn_font_info bad = info;
    bad.outline_style = 3;
    EXPECT_EQ(agsn_font_set(0, wfn.Name().c_str(), &bad, 0), AGSN_E_INVALID_ARG);
    bad = info;
    bad.outline_style = AGSN_FONT_OUTLINE_FONT;
    bad.outline_font = 0;
    EXPECT_EQ(agsn_font_set(0, wfn.Name().c_str(), &bad, 0), AGSN_E_INVALID_ARG);
    bad = info;
    bad.height_defined_by = 7;
    EXPECT_EQ(agsn_font_set(0, wfn.Name().c_str(), &bad, 0), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_get_metrics(0, nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_get_char_codes(0, nullptr, 0, nullptr), AGSN_E_INVALID_ARG);
    EXPECT_EQ(agsn_font_find_ttf_size(nullptr, 10, nullptr), AGSN_E_INVALID_ARG);

    // A font whose outline font is not set draws no outlined text
    bad = info;
    bad.outline_style = AGSN_FONT_OUTLINE_FONT;
    bad.outline_font = 5;
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &bad, 0), AGSN_OK) << agsn_last_error();
    const agsn_font_text layout{100, 20, 0, 0, 100, 0, 1};
    EXPECT_EQ(agsn_font_draw_text(0, "x", &layout), nullptr);
    EXPECT_STREQ(agsn_last_error(), "Font 5 is not set.");
    const agsn_font_text plain{100, 20, 0, 0, 100, 0, 0};
    Image drawn(agsn_font_draw_text(0, "x", &plain));
    EXPECT_TRUE(drawn) << agsn_last_error();
    EXPECT_EQ(agsn_font_draw_text(0, nullptr, &plain), nullptr);
    const agsn_font_text empty{0, 20, 0, 0, 100, 0, 0};
    EXPECT_EQ(agsn_font_draw_text(0, "x", &empty), nullptr);
    const agsn_font_table no_cells{0, 0, 12, 12, 1, 1, 0, 8, 0, 0};
    EXPECT_EQ(agsn_font_draw_table(0, &no_cells), nullptr);
    const agsn_font_table huge{0, 0, 0x7FFFFFFF, 12, 1, 1, 0x7FFFFFFF, 8, 0, 0};
    EXPECT_EQ(agsn_font_draw_table(0, &huge), nullptr);

    // Unloaded, the number is no font; set again, it is
    agsn_font_metrics loaded{};
    ASSERT_EQ(agsn_font_get_metrics(0, &loaded), AGSN_OK);
    EXPECT_GT(loaded.real_height, 0);
    EXPECT_EQ(agsn_font_unload(0), AGSN_OK);
    EXPECT_EQ(agsn_font_get_metrics(0, &metrics), AGSN_E_INVALID_ARG);
    ASSERT_EQ(agsn_font_set(0, wfn.Name().c_str(), &bad, 0), AGSN_OK);
    ASSERT_EQ(agsn_font_get_metrics(0, &metrics), AGSN_OK) << agsn_last_error();
    EXPECT_EQ(metrics.real_height, loaded.real_height);
    // The game set up again unloads every font
    ASSERT_EQ(SetUpGame(16), AGSN_OK);
    EXPECT_EQ(agsn_font_get_metrics(0, &metrics), AGSN_E_INVALID_ARG);
}
