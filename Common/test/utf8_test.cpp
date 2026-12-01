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
#include <cstring>
#include <utility>

#include "gtest/gtest.h"
#include "util/utf8.h"

void TestGetCharBack(const char *utf8_str, const char *first_char_bytes)
{
    const char *read_ptr = utf8_str + strlen(utf8_str);
    for (size_t c = strlen(first_char_bytes) - 1; read_ptr > utf8_str; --c)
    {
        read_ptr = Utf8::BackOneChar(read_ptr, utf8_str);
        ASSERT_EQ(*read_ptr, first_char_bytes[c]);
    }
}

TEST(UTF8, GetCharBack)
{
    const char *test_str1 = "latin";
    const char first_char_bytes1[] = {'l', 'a', 't', 'i', 'n', 0};
    const uint8_t test_str2[] =
        // latin symbols surrounded by unicode
        // 0xE2, 0x80, 0x80 - unicode symbol 0x2000 (non printable)
        {0xE2, 0x80, 0x80, 0xE2, 0x80, 0x80, 'l', 'a', 't', 'i', 'n', 0xE2, 0x80, 0x80, 0xE2, 0x80, 0x80, 0};
    const uint8_t first_char_bytes2[] = {0xE2, 0xE2, 'l', 'a', 't', 'i', 'n', 0xE2, 0xE2, 0};
    const uint8_t test_str3[] =
        // unicode surrounded by spaces
        // kon ni chi ha
        {' ',  ' ',  0xE3, 0x81, 0x93, 0xE3, 0x82, 0x93, 0xE3, 0x81,
         0xAB, 0xE3, 0x81, 0xA1, 0xE3, 0x81, 0xAF, ' ',  ' ',  0};
    const uint8_t first_char_bytes3[] = {' ', ' ', 0xE3, 0xE3, 0xE3, 0xE3, 0xE3, ' ', ' ', 0};
    // unicode only
    const uint8_t test_str4[] = {0xE2, 0x80, 0x80, 0xE2, 0x80, 0x80, 0xE3, 0x81, 0x93, 0xE3, 0x82, 0x93, 0xE3, 0x81,
                                 0xAB, 0xE3, 0x81, 0xA1, 0xE3, 0x81, 0xAF, 0xE2, 0x80, 0x80, 0xE2, 0x80, 0x80, 0};
    const uint8_t first_char_bytes4[] = {0xE2, 0xE2, 0xE3, 0xE3, 0xE3, 0xE3, 0xE3, 0xE2, 0xE2, 0};

    TestGetCharBack(test_str1, first_char_bytes1);
    TestGetCharBack(reinterpret_cast<const char *>(test_str2), reinterpret_cast<const char *>(first_char_bytes2));
    TestGetCharBack(reinterpret_cast<const char *>(test_str3), reinterpret_cast<const char *>(first_char_bytes3));
    TestGetCharBack(reinterpret_cast<const char *>(test_str4), reinterpret_cast<const char *>(first_char_bytes4));
}

namespace
{

using RuneAndLength = std::pair<Utf8::Rune, size_t>;

// Reads one character of text with ReadCharLenient; returns the character and the number of bytes read
RuneAndLength ReadLenient(const char *text)
{
    const char *ptr = text;
    const Utf8::Rune c = Utf8::ReadCharLenient(ptr);
    return {c, static_cast<size_t>(ptr - text)};
}

} // namespace

TEST(UTF8, ReadCharLenientReadsValidForms)
{
    EXPECT_EQ(RuneAndLength('A', 1), ReadLenient("A"));
    EXPECT_EQ(RuneAndLength(0xE9, 2), ReadLenient("\xC3\xA9"));
    EXPECT_EQ(RuneAndLength(0x20AC, 3), ReadLenient("\xE2\x82\xAC"));
    EXPECT_EQ(RuneAndLength(0x1F600, 4), ReadLenient("\xF0\x9F\x98\x80"));
    EXPECT_EQ(RuneAndLength(0x10FFFF, 4), ReadLenient("\xF4\x8F\xBF\xBF"));
    EXPECT_EQ(RuneAndLength(0, 1), ReadLenient("")); // the terminator is read
    EXPECT_EQ(0x20AC, Utf8::PeekCharLenient("\xE2\x82\xAC"));
}

TEST(UTF8, ReadCharLenientReadsMalformedForms)
{
    // A continuation byte without a lead byte: its low six bits
    EXPECT_EQ(RuneAndLength(0, 1), ReadLenient("\x80"));
    EXPECT_EQ(RuneAndLength(')', 1), ReadLenient("\xA9"));
    // A broken sequence: '^', and the byte that broke it is not read
    EXPECT_EQ(RuneAndLength('^', 1), ReadLenient("\xC3"));
    EXPECT_EQ(RuneAndLength('^', 1), ReadLenient("\xC3"
                                                 "A"));
    EXPECT_EQ(RuneAndLength('^', 2), ReadLenient("\xE2\x82"
                                                 "A"));
    EXPECT_EQ(RuneAndLength('^', 3), ReadLenient("\xF0\x9F\x98"));
    EXPECT_EQ(RuneAndLength('^', 1), ReadLenient("\xFF"));
    // An overlong form: the character it encodes
    EXPECT_EQ(RuneAndLength('A', 2), ReadLenient("\xC1\x81"));
    EXPECT_EQ(RuneAndLength(0, 2), ReadLenient("\xC0\x80"));
    EXPECT_EQ(RuneAndLength('/', 3), ReadLenient("\xE0\x80\xAF"));
    // A surrogate or a value past U+10FFFF: U+FFFD
    EXPECT_EQ(RuneAndLength(0xFFFD, 3), ReadLenient("\xED\xA0\x80"));
    EXPECT_EQ(RuneAndLength(0xFFFD, 4), ReadLenient("\xF0\x8D\xA0\x80"));
    EXPECT_EQ(RuneAndLength(0xFFFD, 4), ReadLenient("\xF4\x90\x80\x80"));
    // Lead bytes 0xF8 to 0xFF announce five to eight bytes; the value keeps its low 32 bits
    EXPECT_EQ(RuneAndLength(1, 5), ReadLenient("\xF8\x80\x80\x80\x81"));
    EXPECT_EQ(RuneAndLength(0xFFFD, 6), ReadLenient("\xFD\xBF\xBF\xBF\xBF\xBF"));
    EXPECT_EQ(RuneAndLength(0xFFFD, 7), ReadLenient("\xFE\x83\xBF\xBF\xBF\xBF\xBF"));
    EXPECT_EQ(RuneAndLength(1, 8), ReadLenient("\xFF\x80\x80\x80\x80\x80\x80\x81"));
    EXPECT_EQ(RuneAndLength(0x41, 8), ReadLenient("\xFF\xBF\x80\x80\x80\x80\x81\x81"));
}

TEST(UTF8, LeadByteLengthCountsTheLeadingBits)
{
    EXPECT_EQ(1u, Utf8::LeadByteLength('A'));
    EXPECT_EQ(1u, Utf8::LeadByteLength('\x80'));
    EXPECT_EQ(1u, Utf8::LeadByteLength('\xBF'));
    EXPECT_EQ(2u, Utf8::LeadByteLength('\xC3'));
    EXPECT_EQ(3u, Utf8::LeadByteLength('\xE2'));
    EXPECT_EQ(4u, Utf8::LeadByteLength('\xF0'));
    EXPECT_EQ(5u, Utf8::LeadByteLength('\xF8'));
    EXPECT_EQ(6u, Utf8::LeadByteLength('\xFC'));
    EXPECT_EQ(7u, Utf8::LeadByteLength('\xFE'));
    EXPECT_EQ(8u, Utf8::LeadByteLength('\xFF'));
}

TEST(UTF8, CharCountLenientStopsAtACharacterThatReadsAsZero)
{
    size_t byte_len = 99;
    EXPECT_EQ(0u, Utf8::CharCountLenient("", byte_len));
    EXPECT_EQ(0u, byte_len);
    EXPECT_EQ(3u, Utf8::CharCountLenient("A\xC3\xA9\xF0\x9F\x98\x80", byte_len));
    EXPECT_EQ(7u, byte_len);
    EXPECT_EQ(2u, Utf8::CharCountLenient("a\xC3", byte_len));
    EXPECT_EQ(2u, byte_len);
    EXPECT_EQ(1u, Utf8::CharCountLenient("a\x80"
                                         "b",
                                         byte_len));
    EXPECT_EQ(1u, byte_len);
    // The byte length is that of what was read, less one
    EXPECT_EQ(1u, Utf8::CharCountLenient("a\xC0\x80"
                                         "b",
                                         byte_len));
    EXPECT_EQ(2u, byte_len);
    EXPECT_EQ(3u, Utf8::CharCountLenient("\xC3"
                                         "Ab"));
}

TEST(UTF8, SkipCharsLenientStopsAtACharacterThatReadsAsZero)
{
    const char *text = "A\xC3\xA9\xE2\x82\xAC";
    EXPECT_EQ(text, Utf8::SkipCharsLenient(text, 0));
    EXPECT_EQ(text + 3, Utf8::SkipCharsLenient(text, 2));
    EXPECT_EQ(text + 6, Utf8::SkipCharsLenient(text, 3));
    EXPECT_EQ(text + 6, Utf8::SkipCharsLenient(text, 10));
    const char *cut = "a\x80"
                      "b";
    EXPECT_EQ(cut + 1, Utf8::SkipCharsLenient(cut, 5));
    const char *broken = "\xC3"
                         "A";
    EXPECT_EQ(broken + 1, Utf8::SkipCharsLenient(broken, 1));
}

TEST(UTF8, CompareLenientComparesCodes)
{
    EXPECT_EQ(0, Utf8::CompareLenient("\xC3\x84", "\xC3\xA4", SIZE_MAX, true));
    EXPECT_EQ(0xC4 - 0xE4, Utf8::CompareLenient("\xC3\x84", "\xC3\xA4", SIZE_MAX, false));
    EXPECT_EQ(0, Utf8::CompareLenient("\xCE\xA3", "\xCF\x83", SIZE_MAX, true));
    EXPECT_EQ(0, Utf8::CompareLenient("abc", "abd", 2, false));
    EXPECT_EQ(-1, Utf8::CompareLenient("abc", "abd", 3, false));
    EXPECT_EQ(0, Utf8::CompareLenient("x", "y", 0, false));
    EXPECT_EQ('c', Utf8::CompareLenient("abc", "ab", SIZE_MAX, false));
    EXPECT_EQ(0, Utf8::CompareLenient("\xC1\x81", "a", SIZE_MAX, true));
    EXPECT_EQ(0, Utf8::CompareLenient("a\x80"
                                      "b",
                                      "a", SIZE_MAX, false));
    EXPECT_EQ(0, Utf8::CompareLenient("\xED\xA0\x80", "\xEF\xBF\xBD", SIZE_MAX, false));
}

TEST(UTF8, FindLenientStepsByTheLeadByte)
{
    const char *hello = "hello";
    EXPECT_EQ(hello + 2, Utf8::FindLenient(hello, "ll", false));
    EXPECT_EQ(hello, Utf8::FindLenient(hello, "", false));
    EXPECT_EQ(nullptr, Utf8::FindLenient(hello, "L", false));
    EXPECT_EQ(hello + 2, Utf8::FindLenient(hello, "L", true));
    EXPECT_EQ(nullptr, Utf8::FindLenient("", "", false));
    const char *upper = "\xC3\x84"
                        "BC";
    EXPECT_EQ(upper + 2, Utf8::FindLenient(upper, "bc", true));
    EXPECT_EQ(upper, Utf8::FindLenient(upper, "\xC3\xA4", true));
    const char *overlong = "\xC1\x81"
                           "b";
    EXPECT_EQ(overlong, Utf8::FindLenient(overlong, "ab", true));
    // 0xFF announces eight bytes: the seven after it are not tried
    const char *ff = "a\xFF"
                     "bcdefghijk";
    EXPECT_EQ(nullptr, Utf8::FindLenient(ff, "c", false));
    EXPECT_EQ(ff + 10, Utf8::FindLenient(ff, "j", false));
}

TEST(UTF8, MapCharsInPlaceLenientWritesTheMappedForms)
{
    char mixed[] = "\xC3\x84"
                   "B\xCE\xA3\xE2\x82\xAC";
    Utf8::MapCharsInPlaceLenient(mixed, Utf8::ToLower);
    EXPECT_STREQ("\xC3\xA4"
                 "b\xCF\x83\xE2\x82\xAC",
                 mixed);
    Utf8::MapCharsInPlaceLenient(mixed, Utf8::ToUpper);
    EXPECT_STREQ("\xC3\x84"
                 "B\xCE\xA3\xE2\x82\xAC",
                 mixed);
    // A shorter form moves the rest of the text
    char dotted[] = "\xC4\xB0"
                    "X";
    Utf8::MapCharsInPlaceLenient(dotted, Utf8::ToLower);
    EXPECT_STREQ("ix", dotted);
    char dotless[] = "\xC4\xB1"
                     "x";
    Utf8::MapCharsInPlaceLenient(dotless, Utf8::ToUpper);
    EXPECT_STREQ("IX", dotless);
    char overlong[] = "\xC1\xA1"
                      "b";
    Utf8::MapCharsInPlaceLenient(overlong, Utf8::ToUpper);
    EXPECT_STREQ("AB", overlong);
    // A broken sequence's lead byte announces two bytes: 'A' is passed over
    char broken[] = "\xC3"
                    "AB";
    Utf8::MapCharsInPlaceLenient(broken, Utf8::ToLower);
    EXPECT_STREQ("\xC3"
                 "Ab",
                 broken);
    // A lead byte at the end steps past the terminator (here onto the zeros that pad the array)
    char at_end[8] = "A\xC3";
    Utf8::MapCharsInPlaceLenient(at_end, Utf8::ToLower);
    EXPECT_STREQ("a\xC3", at_end);
}

TEST(UTF8, ToUpperMapsUnicodeCase)
{
    EXPECT_EQ('A', Utf8::ToUpper('a'));
    EXPECT_EQ('A', Utf8::ToUpper('A'));
    EXPECT_EQ(0xC9, Utf8::ToUpper(0xE9));
    EXPECT_EQ(0x178, Utf8::ToUpper(0xFF));
    EXPECT_EQ(0x100, Utf8::ToUpper(0x101));
    EXPECT_EQ('I', Utf8::ToUpper(0x131));
    EXPECT_EQ('S', Utf8::ToUpper(0x17F));
    EXPECT_EQ(0x3A3, Utf8::ToUpper(0x3C3));
    EXPECT_EQ(0x416, Utf8::ToUpper(0x436));
    EXPECT_EQ(0x20AC, Utf8::ToUpper(0x20AC));
    EXPECT_EQ(-1, Utf8::ToUpper(-1));
}

TEST(UTF8, IsSpaceTestsUnicodeSpaceSeparators)
{
    const Utf8::Rune spaces[] = {' ',    '\t',   '\r',   '\n',   '\f',   '\v',  0x1680,
                                 0x2000, 0x2003, 0x200A, 0x2028, 0x202F, 0x3000};
    for (Utf8::Rune c : spaces)
        EXPECT_TRUE(Utf8::IsSpace(c)) << c;
    const Utf8::Rune others[] = {0, 'a', 0xA0, 0x85, 0x200B, 0x2029, 0x205F, 0xFFFD};
    for (Utf8::Rune c : others)
        EXPECT_FALSE(Utf8::IsSpace(c)) << c;
}
