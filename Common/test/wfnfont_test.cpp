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
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "data/assetmanager.h"
#include "font/agsfontrenderer.h"
#include "font/fonts.h"
#include "font/wfnfont.h"
#include "font/wfnfontrenderer.h"
#include "game/game_struct_defines.h"
#include "gfx/bitmap.h"
#include "gtest/gtest.h"
#include "util/directory.h"
#include "util/file.h"
#include "util/memorystream.h"
#include "util/path.h"
#include "util/stream.h"

using namespace AGS::Common;

namespace
{

// A character table entry of the extended format: character code, glyph offset.
using CharEntry = std::pair<uint32_t, uint32_t>;

// Builds an extended ("WGT Font File 2") font: the 32-byte header, then the
// glyph table, then the character table.
std::vector<uint8_t> MakeExtendedFont(uint32_t bits_per_pixel, uint32_t base_shade, const std::vector<uint8_t> &glyphs,
                                      const std::vector<CharEntry> &chars, uint32_t flags = 0)
{
    const uint32_t header_size = 8 * sizeof(uint32_t);
    const uint32_t glyph_table_at = 15 + header_size;
    const uint32_t char_table_at = glyph_table_at + static_cast<uint32_t>(glyphs.size());

    std::vector<uint8_t> data;
    Stream out(std::make_unique<VectorStream>(data, kStream_Write));
    out.Write("WGT Font File 2", 15);
    out.WriteInt32(header_size);
    out.WriteInt32(flags);
    out.WriteInt32(bits_per_pixel);
    out.WriteInt32(glyph_table_at);
    out.WriteInt32(static_cast<int32_t>(glyphs.size()));
    out.WriteInt32(char_table_at);
    out.WriteInt32(static_cast<int32_t>(chars.size() * 2 * sizeof(uint32_t)));
    out.WriteInt32(base_shade);
    out.Write(glyphs.data(), glyphs.size());
    for (const CharEntry &entry : chars)
    {
        out.WriteInt32(entry.first);
        out.WriteInt32(entry.second);
    }
    return data;
}

// Two 4-bit glyphs: a 2x2 one at offset 0 (shades 8 and 15, then 0 and 1) and
// a 1x1 one at offset 6 (shade 8).
const std::vector<uint8_t> kFourBitGlyphs = {2, 0, 2, 0, 0x8F, 0x01, 1, 0, 1, 0, 0x80};

WFNError ReadFont(WFNFont &font, const std::vector<uint8_t> &data)
{
    Stream in(std::make_unique<VectorStream>(data));
    return font.ReadFromFile(&in, static_cast<soff_t>(data.size()));
}

} // namespace

TEST(WFNFont, ExtendedFontReadsGlyphsSharedByCharacters)
{
    // The character table is not in code order and two characters share a glyph.
    const std::vector<uint8_t> data = MakeExtendedFont(4, 8, kFourBitGlyphs, {{'C', 0}, {'A', 0}, {'B', 6}});
    WFNFont font;
    ASSERT_EQ(kWFNErr_NoError, ReadFont(font, data));

    EXPECT_EQ(4, font.GetBitsPerPixel());
    EXPECT_EQ(8u, font.GetBaseShadeIndex());
    EXPECT_EQ(static_cast<size_t>('C') + 1, font.GetCharCount());
    EXPECT_EQ(2, font.GetHeight());
    EXPECT_EQ(1, font.GetBBox().Right);
    EXPECT_EQ(1, font.GetBBox().Bottom);

    const WFNChar &a = font.GetChar('A');
    ASSERT_TRUE(a.IsValid());
    EXPECT_EQ(2, a.Width);
    EXPECT_EQ(2, a.Height);
    EXPECT_EQ(4, a.BitsPerPixel);
    EXPECT_EQ(1u, a.GetRowByteCount()); // two 4-bit pixels per row
    EXPECT_EQ(0x8F, a.Data[0]);
    EXPECT_EQ(0x01, a.Data[1]);

    const WFNChar &b = font.GetChar('B');
    ASSERT_TRUE(b.IsValid());
    EXPECT_EQ(1, b.Width);
    EXPECT_EQ(1, b.Height);
    EXPECT_EQ(0x80, b.Data[0]);

    EXPECT_EQ(a.Data, font.GetChar('C').Data);
    EXPECT_FALSE(font.GetChar('D').IsValid());
    EXPECT_FALSE(font.GetChar(0).IsValid());
}

TEST(WFNFont, ExtendedFontRejectsUnknownFlags)
{
    const std::vector<uint8_t> data = MakeExtendedFont(4, 8, kFourBitGlyphs, {{'A', 0}}, 1);
    WFNFont font;
    EXPECT_EQ(kWFNErr_UnsupportedFlags, ReadFont(font, data));
}

TEST(WFNFont, ExtendedFontRejectsDuplicateCharacterCodes)
{
    const std::vector<uint8_t> data = MakeExtendedFont(4, 8, kFourBitGlyphs, {{'A', 0}, {'A', 6}});
    WFNFont font;
    EXPECT_EQ(kWFNErr_BadCharacterTable, ReadFont(font, data));
}

TEST(WFNFont, ExtendedFontSkipsGlyphOffsetPastTheTable)
{
    const std::vector<uint8_t> data = MakeExtendedFont(4, 8, kFourBitGlyphs, {{'A', 100}, {'B', 6}});
    WFNFont font;
    EXPECT_EQ(kWFNErr_HasBadCharacters, ReadFont(font, data));
    EXPECT_FALSE(font.GetChar('A').IsValid());
    EXPECT_TRUE(font.GetChar('B').IsValid());
}

TEST(WFNFont, ExtendedFontTruncatesGlyphShortOfPixels)
{
    // A 2x4 glyph needs 4 bytes of pixels, only 2 are stored.
    const std::vector<uint8_t> glyphs = {2, 0, 4, 0, 0x8F, 0x01};
    const std::vector<uint8_t> data = MakeExtendedFont(4, 8, glyphs, {{'A', 0}});
    WFNFont font;
    EXPECT_EQ(kWFNErr_HasBadCharacters, ReadFont(font, data));
    EXPECT_EQ(2, font.GetChar('A').Width);
    EXPECT_EQ(2, font.GetChar('A').Height);
}

TEST(WFNFont, ClassicFontReadsOneBitGlyphs)
{
    // Signature, 16-bit offset table address, one 3x2 glyph at offset 17,
    // then the offset table: codes 0 to 'A', only 'A' has a glyph.
    const uint16_t table_at = 17 + 6;
    std::vector<uint8_t> data;
    Stream out(std::make_unique<VectorStream>(data, kStream_Write));
    out.Write("WGT Font File  ", 15);
    out.WriteInt16(table_at);
    const uint8_t glyph[] = {3, 0, 2, 0, 0xA0, 0x40};
    out.Write(glyph, sizeof(glyph));
    for (int code = 0; code < 'A'; ++code)
        out.WriteInt16(0);
    out.WriteInt16(17);

    WFNFont font;
    ASSERT_EQ(kWFNErr_NoError, ReadFont(font, data));
    EXPECT_EQ(1, font.GetBitsPerPixel());
    EXPECT_EQ(static_cast<size_t>('A') + 1, font.GetCharCount());
    EXPECT_EQ(2, font.GetHeight());

    const WFNChar &a = font.GetChar('A');
    ASSERT_TRUE(a.IsValid());
    EXPECT_EQ(3, a.Width);
    EXPECT_EQ(2, a.Height);
    EXPECT_EQ(1, a.BitsPerPixel);
    EXPECT_EQ(1u, a.GetRowByteCount());
    EXPECT_EQ(0xA0, a.Data[0]);
    EXPECT_EQ(0x40, a.Data[1]);
    EXPECT_FALSE(font.GetChar(0).IsValid());
}

TEST(WFNFont, RejectsUnknownSignature)
{
    std::vector<uint8_t> data(64, 0);
    WFNFont font;
    EXPECT_EQ(kWFNErr_BadSignature, ReadFont(font, data));
}

namespace
{

// A 1-bit extended font in which each character's glyph is a filled square of a size of its own, so that the
// width and the height of a text say which codes it was read as: 'A' 1, '^' 2, U+00E9 4, U+20AC 8, ')' 16,
// U+FFFD 32. Other codes have no glyph (width 0).
std::vector<uint8_t> MakeSizeCodedFont()
{
    const std::pair<uint32_t, uint16_t> sizes[] = {{'A', 1}, {'^', 2}, {0xE9, 4}, {0x20AC, 8}, {')', 16}, {0xFFFD, 32}};
    std::vector<uint8_t> glyphs;
    std::vector<CharEntry> chars;
    for (const auto &code_size : sizes)
    {
        chars.emplace_back(code_size.first, static_cast<uint32_t>(glyphs.size()));
        const uint16_t size = code_size.second;
        glyphs.push_back(static_cast<uint8_t>(size));
        glyphs.push_back(0);
        glyphs.push_back(static_cast<uint8_t>(size));
        glyphs.push_back(0);
        glyphs.insert(glyphs.end(), static_cast<size_t>((size + 7) / 8) * size, 0xFF);
    }
    return MakeExtendedFont(1, 8, glyphs, chars);
}

const char *const kFontFile = "agsfnt0.wfn";

} // namespace

// Fixture for the font code's reading of UTF-8 text. The globals it touches: the font renderers and font 0
// (shutdown_font_renderer in TearDown), and a directory in the working directory that holds the font file, named
// for the test so that tests run at the same time in separate processes do not share it.
class WFNFontText : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _fontDir = String::FromFormat("wfnfont_text_%s", testing::UnitTest::GetInstance()->current_test_info()->name());
        Directory::DeleteDirectoryTree(_fontDir);
        ASSERT_TRUE(Directory::CreateDirectory(_fontDir));
        const std::vector<uint8_t> data = MakeSizeCodedFont();
        {
            auto out = File::CreateFile(Path::ConcatPaths(_fontDir, kFontFile));
            ASSERT_TRUE(out);
            out->Write(data.data(), data.size());
        }
        ASSERT_EQ(kAssetNoError, _assets.AddLibrary(_fontDir));
        init_font_renderer(&_assets);
        FontDef def;
        def.SourceFileName = kFontFile;
        ASSERT_TRUE(load_font_size(0, def));
    }

    void TearDown() override
    {
        shutdown_font_renderer();
        _assets.RemoveAllLibraries();
        Directory::DeleteDirectoryTree(_fontDir);
    }

    String _fontDir;
    AssetManager _assets;
};

TEST_F(WFNFontText, TextWidthReadsUtf8)
{
    EXPECT_EQ(1, get_text_width("A", 0));
    EXPECT_EQ(4, get_text_width("\xC3\xA9", 0));
    EXPECT_EQ(8, get_text_width("\xE2\x82\xAC", 0));
    EXPECT_EQ(13, get_text_width("A\xC3\xA9\xE2\x82\xAC", 0));
    // U+1F600 is looked up by its low 16 bits, which have no glyph
    EXPECT_EQ(0, get_text_width("\xF0\x9F\x98\x80", 0));
    EXPECT_EQ(0, get_text_width("", 0));
}

TEST_F(WFNFontText, TextWidthOfMalformedText)
{
    EXPECT_EQ(3, get_text_width("A\xC3", 0)); // 'A', '^'
    EXPECT_EQ(3, get_text_width("\xC3"
                                "A",
                                0));
    EXPECT_EQ(1, get_text_width("\xC1\x81", 0));      // overlong 'A'
    EXPECT_EQ(32, get_text_width("\xED\xA0\x80", 0)); // a surrogate reads as U+FFFD
    EXPECT_EQ(16, get_text_width("\xA9", 0));         // a lone continuation byte reads as its low bits, ')'
    EXPECT_EQ(2, get_text_width("\xFF", 0));
    EXPECT_EQ(1, get_text_width("A\x80"
                                "A",
                                0)); // 0x80 reads as the end of the text
}

TEST_F(WFNFontText, TextHeightReadsUtf8)
{
    WFNFontRenderer renderer(&_assets);
    FontRenderParams params;
    FontMetrics metrics;
    ASSERT_TRUE(renderer.LoadFromDiskEx(1, 0, kFontFile, &params, &metrics));
    EXPECT_EQ(1, renderer.GetTextHeight("A", 1));
    EXPECT_EQ(8, renderer.GetTextHeight("A\xE2\x82\xAC\xC3\xA9", 1));
    EXPECT_EQ(2, renderer.GetTextHeight("A\xC3", 1));
    EXPECT_EQ(32, renderer.GetTextHeight("\xED\xA0\x80", 1));
    EXPECT_EQ(1, renderer.GetTextHeight("A\x80\xC3\xA9", 1));
    renderer.FreeMemory(1);
}

TEST_F(WFNFontText, RenderTextDrawsTheCodesRead)
{
    Bitmap bmp;
    ASSERT_TRUE(bmp.Create(16, 8, 32));
    bmp.Clear(0);
    // 'A' (1x1 at x 0), then '^' for the broken sequence (2x2 at x 1)
    wouttextxy(&bmp, 0, 0, 0, 0xFFFFFFFF, "A\xC3");
    EXPECT_NE(0, bmp.GetPixel(0, 0));
    EXPECT_EQ(0, bmp.GetPixel(0, 1));
    EXPECT_NE(0, bmp.GetPixel(1, 0));
    EXPECT_NE(0, bmp.GetPixel(2, 1));
    EXPECT_EQ(0, bmp.GetPixel(3, 0));
    EXPECT_EQ(0, bmp.GetPixel(1, 2));
}

TEST_F(WFNFontText, SplitLinesReadsUtf8)
{
    SplitLines lines;
    ASSERT_EQ(2u, split_lines("A\xC3\xA9"
                              "A",
                              lines, 5, 0));
    EXPECT_STREQ("A\xC3\xA9", lines[0].GetCStr());
    EXPECT_STREQ("A", lines[1].GetCStr());
}

TEST_F(WFNFontText, SplitLinesOfMalformedText)
{
    // A line holds each character as read and written again in UTF-8
    SplitLines lines;
    ASSERT_EQ(1u, split_lines("\xC1\x81"
                              "A",
                              lines, INT32_MAX, 0));
    EXPECT_STREQ("AA", lines[0].GetCStr());
    ASSERT_EQ(1u, split_lines("\xC3"
                              "A",
                              lines, INT32_MAX, 0));
    EXPECT_STREQ("^A", lines[0].GetCStr());
    ASSERT_EQ(1u, split_lines("\xED\xA0\x80", lines, INT32_MAX, 0));
    EXPECT_STREQ("\xEF\xBF\xBD", lines[0].GetCStr());
    ASSERT_EQ(1u, split_lines("a\x80"
                              "b",
                              lines, INT32_MAX, 0));
    EXPECT_STREQ("ab", lines[0].GetCStr());
    // The line is cut at the byte offset of the split in the source text, which is past the third 'A' as
    // written again
    ASSERT_EQ(2u, split_lines("\xC1\x81\xC1\x81\xC1\x81", lines, 2, 0));
    EXPECT_STREQ("AAA", lines[0].GetCStr());
    EXPECT_STREQ("A", lines[1].GetCStr());
}
