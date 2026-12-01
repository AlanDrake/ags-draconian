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
// The script's String methods that read text character by character, and the
// text parser, on UTF-8 text: ASCII, two-, three- and four-byte characters,
// case outside ASCII, white space outside ASCII. A script string comes from a
// game file, a script or the player and may hold any bytes, so the malformed
// cases pin how such bytes read (C3, script ABI): a continuation byte without a
// lead byte reads as its low six bits (0x80 as the end of the text), a
// sequence that a byte breaks reads as '^' and goes on at that byte, an
// overlong form reads as the character it encodes, a surrogate or a value past
// U+10FFFF reads as U+FFFD, and the byte 0xFF announces seven continuation
// bytes. Some cases pin results that do not look right (a byte length that
// stays when a case change shortens the text, a search that steps over bytes);
// they are what games get today.
//
//=============================================================================
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "game/dialog/parser.h"
#include "game/dynobj/script_string.h"
#include "game/lib/string.h"
#include "game/runtime_defines.h"
#include "game/words_dictionary.h"
#include "gtest/gtest.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/dynobj/managed_object_pool.h"
#include "util/string.h"

using namespace AGS::Common;

// Fixture for the script's text functions. The engine global it touches: the managed pool, which holds every
// script string a test makes and is emptied in TearDown.
class ScriptText : public ::testing::Test
{
protected:
    void TearDown() override { pool.Reset(); }

    static const char *Str(const char *text) { return CreateNewScriptString(text); }

    // The length in bytes that a script string's header records
    static uint32_t ByteLength(const char *script_string) { return ScriptString::GetHeader(script_string).Length; }
};

namespace
{

// Valid text: 'A', U+00E9, U+20AC, U+1F600, 'b'
const char *const kMixed = "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"
                           "b";

} // namespace

TEST_F(ScriptText, LengthCountsCharacters)
{
    EXPECT_EQ(0, String_GetLength(Str("")));
    EXPECT_EQ(5, String_GetLength(Str("Hello")));
    const char *mixed = Str(kMixed);
    EXPECT_EQ(5, String_GetLength(mixed));
    EXPECT_EQ(11u, ByteLength(mixed));
}

TEST_F(ScriptText, LengthOfMalformedText)
{
    struct Case
    {
        const char *Text;
        int Length;
        uint32_t Bytes;
    };
    const Case cases[] = {
        {"a\xA9"
         "b",
         3, 3},          // a lone continuation byte is a character
        {"a\xC3", 2, 2}, // a lead byte at the end reads as '^'
        {"\xC3"
         "Ab",
         3, 3},                     // a lead byte before a byte that does not continue it reads as '^'
        {"\xC1\x81", 1, 2},         // an overlong form is one character
        {"\xED\xA0\x80", 1, 3},     // a surrogate is one character
        {"\xF4\x90\x80\x80", 1, 4}, // a value past U+10FFFF is one character
        {"\xF0\x9F\x98", 1, 3},     // a four-byte form cut short at the end
        {"a\xFF"
         "b",
         3, 3}, // 0xFF before a byte that does not continue it
        {"\xFF", 1, 1},
        {"\xFF\x80\x80\x80\x80\x80\x80\x81"
         "z",
         2, 9}, // 0xFF takes seven continuation bytes
        // The text ends at a character that reads as 0. Only the header is read: the string's copy holds the
        // bytes up to and including that character's first byte
        {"a\x80"
         "bc",
         1, 1},
        {"a\xC0\x80"
         "b",
         1, 2},
    };
    for (const Case &c : cases)
    {
        const char *s = Str(c.Text);
        EXPECT_EQ(c.Length, String_GetLength(s)) << testing::PrintToString(std::string(c.Text));
        EXPECT_EQ(c.Bytes, ByteLength(s)) << testing::PrintToString(std::string(c.Text));
    }
}

TEST_F(ScriptText, CharsReadsCharacterCodes)
{
    const char *mixed = Str(kMixed);
    EXPECT_EQ('A', String_GetChars(mixed, 0));
    EXPECT_EQ(0xE9, String_GetChars(mixed, 1));
    EXPECT_EQ(0x20AC, String_GetChars(mixed, 2));
    EXPECT_EQ(0x1F600, String_GetChars(mixed, 3));
    EXPECT_EQ('b', String_GetChars(mixed, 4));
    EXPECT_EQ(0, String_GetChars(mixed, 5));
    EXPECT_EQ(0, String_GetChars(mixed, -1));
    // Backwards and forwards again: the header's cached offset is used and passed
    EXPECT_EQ(0x1F600, String_GetChars(mixed, 3));
    EXPECT_EQ(0xE9, String_GetChars(mixed, 1));
    EXPECT_EQ('b', String_GetChars(mixed, 4));
    EXPECT_EQ('A', String_GetChars(mixed, 0));
}

TEST_F(ScriptText, CharsOfMalformedText)
{
    EXPECT_EQ(0x29, String_GetChars(Str("a\xA9"), 1));
    const char *broken = Str("\xC3"
                             "Ab");
    EXPECT_EQ('^', String_GetChars(broken, 0));
    EXPECT_EQ('A', String_GetChars(broken, 1));
    EXPECT_EQ('b', String_GetChars(broken, 2));
    const char *overlong = Str("\xC1\x81"
                               "z");
    EXPECT_EQ('A', String_GetChars(overlong, 0));
    EXPECT_EQ('z', String_GetChars(overlong, 1));
    EXPECT_EQ(0xFFFD, String_GetChars(Str("\xED\xA0\x80"), 0));
    EXPECT_EQ(0xFFFD, String_GetChars(Str("\xF4\x90\x80\x80"), 0));
    EXPECT_EQ('^', String_GetChars(Str("\xF0\x9F\x98"), 0));
    const char *ff = Str("a\xFF"
                         "b");
    EXPECT_EQ('^', String_GetChars(ff, 1));
    EXPECT_EQ('b', String_GetChars(ff, 2));
    const char *ff_long = Str("\xFF\x80\x80\x80\x80\x80\x80\x81"
                              "z");
    EXPECT_EQ(1, String_GetChars(ff_long, 0));
    // Six continuation bytes and a byte that is not one: '^'
    const char *ff_short = Str("\xFF\x80\x80\x80\x80\x80\x81"
                               "z");
    EXPECT_EQ('^', String_GetChars(ff_short, 0));
    EXPECT_EQ('z', String_GetChars(ff_short, 1));
    EXPECT_EQ('z', String_GetChars(ff_long, 1));
}

TEST_F(ScriptText, SubstringAndTruncateCountCharacters)
{
    const char *mixed = Str(kMixed);
    EXPECT_STREQ("\xC3\xA9\xE2\x82\xAC", String_Substring(mixed, 1, 2));
    EXPECT_EQ(2, String_GetLength(String_Substring(mixed, 1, 2)));
    EXPECT_STREQ("", String_Substring(mixed, 5, 1));
    EXPECT_STREQ("A\xC3\xA9\xE2\x82\xAC", String_Truncate(mixed, 3));
    EXPECT_EQ(mixed, String_Truncate(mixed, 10));

    EXPECT_STREQ("A", String_Substring(Str("\xC3"
                                           "Ab"),
                                       1, 1));
    EXPECT_STREQ("\xC1\x81", String_Truncate(Str("\xC1\x81"
                                                 "z"),
                                             1));
    EXPECT_STREQ("a\xFF", String_Truncate(Str("a\xFF"
                                              "b"),
                                          2));
}

TEST_F(ScriptText, AppendCharEncodesTheCode)
{
    const char *x = Str("x");
    EXPECT_STREQ("xA", String_AppendChar(x, 'A'));
    EXPECT_STREQ("x\xC3\xA9", String_AppendChar(x, 0xE9));
    EXPECT_EQ(2, String_GetLength(String_AppendChar(x, 0xE9)));
    EXPECT_STREQ("x\xC2\x80", String_AppendChar(x, 0x80));
    EXPECT_STREQ("x\xDF\xBF", String_AppendChar(x, 0x7FF));
    EXPECT_STREQ("x\xE0\xA0\x80", String_AppendChar(x, 0x800));
    EXPECT_STREQ("x\xEF\xBF\xBF", String_AppendChar(x, 0xFFFF));
    EXPECT_STREQ("x\xF0\x90\x80\x80", String_AppendChar(x, 0x10000));
    EXPECT_STREQ("x\xF4\x8F\xBF\xBF", String_AppendChar(x, 0x10FFFF));
    // A code that is not a character is written as U+FFFD
    EXPECT_STREQ("x\xEF\xBF\xBD", String_AppendChar(x, 0xD800));
    EXPECT_STREQ("x\xEF\xBF\xBD", String_AppendChar(x, 0xDFFF));
    EXPECT_STREQ("x\xEF\xBF\xBD", String_AppendChar(x, 0x110000));
    EXPECT_STREQ("x\xEF\xBF\xBD", String_AppendChar(x, -1));
    // 0 is one byte, counted as a character
    const char *nul = String_AppendChar(x, 0);
    EXPECT_STREQ("x", nul);
    EXPECT_EQ(2, String_GetLength(nul));
    EXPECT_EQ(2u, ByteLength(nul));
}

TEST_F(ScriptText, ReplaceCharAtReplacesOneCharacter)
{
    const char *s = Str("A\xC3\xA9\xE2\x82\xAC");
    EXPECT_STREQ("Ae\xE2\x82\xAC", String_ReplaceCharAt(s, 1, 'e'));
    EXPECT_STREQ("\xE2\x82\xAC\xC3\xA9\xE2\x82\xAC", String_ReplaceCharAt(s, 0, 0x20AC));
    EXPECT_STREQ("A\xC3\xA9\xF0\x9F\x98\x80", String_ReplaceCharAt(s, 2, 0x1F600));
    EXPECT_STREQ("A\xC3\xA9\xEF\xBF\xBD", String_ReplaceCharAt(s, 2, 0xD800));

    // The bytes replaced are as many as the character read takes in UTF-8, not as many as it was read from
    const char *overlong = String_ReplaceCharAt(Str("\xC1\x81"
                                                    "b"),
                                                0, 'x');
    EXPECT_STREQ("x\x81"
                 "b",
                 overlong);
    EXPECT_EQ(2, String_GetLength(overlong));
    EXPECT_EQ(3u, ByteLength(overlong));
    EXPECT_STREQ("x\x80"
                 "b",
                 String_ReplaceCharAt(Str("\xF0\x8D\xA0\x80"
                                          "b"),
                                      0, 'x'));
    EXPECT_STREQ("xb", String_ReplaceCharAt(Str("\xED\xA0\x80"
                                                "b"),
                                            0, 'x'));
    EXPECT_STREQ("xAb", String_ReplaceCharAt(Str("\xC3"
                                                 "Ab"),
                                             0, 'x'));
}

TEST_F(ScriptText, ReverseReversesCharacters)
{
    EXPECT_STREQ("cba", String_Reverse(Str("abc")));
    EXPECT_STREQ("\xE2\x82\xAC\xC3\xA9"
                 "A",
                 String_Reverse(Str("A\xC3\xA9\xE2\x82\xAC")));
}

TEST_F(ScriptText, TrimRemovesUnicodeWhiteSpace)
{
    const char *trimmed = String_Trim(Str("  \xE3\x80\x80 H\xC3\xA9\xE2\x80\x83 \t\r\n\f\v"));
    EXPECT_STREQ("H\xC3\xA9", trimmed);
    EXPECT_EQ(2, String_GetLength(trimmed));
    // U+1680, U+2000, U+200A, U+2028, U+202F
    EXPECT_STREQ("x", String_Trim(Str("\xE1\x9A\x80\xE2\x80\x80"
                                      "x\xE2\x80\x8A\xE2\x80\xA8\xE2\x80\xAF")));
    // U+00A0, U+0085 and U+205F are not white space here
    EXPECT_STREQ("\xC2\xA0x\xC2\x85", String_Trim(Str(" \xC2\xA0x\xC2\x85 ")));
    EXPECT_STREQ("\xE2\x81\x9F"
                 "x",
                 String_Trim(Str("\xE2\x81\x9F"
                                 "x")));
    EXPECT_STREQ("", String_Trim(Str(" \xE3\x80\x80 ")));
    EXPECT_STREQ("", String_Trim(Str("")));
}

TEST_F(ScriptText, TrimOfMalformedText)
{
    // An overlong space and a lone 0xA0 (its low bits are a space) are white space at the front;
    // at the back, a byte is looked at from the last byte that is not a continuation byte
    EXPECT_STREQ("x", String_Trim(Str("\xC0\xA0"
                                      "x")));
    EXPECT_STREQ("x", String_Trim(Str("\xA0"
                                      "x")));
    EXPECT_STREQ("x", String_Trim(Str("x\xC0\xA0")));
    EXPECT_STREQ("x\xA0", String_Trim(Str("x\xA0")));
}

TEST_F(ScriptText, SplitTrimsUnicodeWhiteSpace)
{
    void *arr = String_Split(Str("a ,\xE3\x80\x80"
                                 "b\xE2\x80\x83"),
                             ",", 2 /* trim */);
    std::vector<void *> items;
    ASSERT_TRUE(DynamicArrayHelpers::ResolvePointerArray(arr, items));
    ASSERT_EQ(2u, items.size());
    EXPECT_STREQ("a", static_cast<const char *>(items[0]));
    EXPECT_STREQ("b", static_cast<const char *>(items[1]));
}

TEST_F(ScriptText, CompareToWithoutCaseFoldsUnicodeCase)
{
    EXPECT_EQ(0, String_CompareTo("\xC3\x84"
                                  "BC",
                                  "\xC3\xA4"
                                  "bc",
                                  kScCaseInsensitive));
    EXPECT_EQ(0, String_CompareTo("\xCE\xA3", "\xCF\x83", kScCaseInsensitive)); // Greek
    EXPECT_EQ(0, String_CompareTo("\xD0\x96", "\xD0\xB6", kScCaseInsensitive)); // Cyrillic
    EXPECT_EQ(0, String_CompareTo("\xC4\x80", "\xC4\x81", kScCaseInsensitive)); // Latin Extended-A
    EXPECT_EQ(0, String_CompareTo("\xC4\xB0", "i", kScCaseInsensitive));        // U+0130 lower case is 'i'
    EXPECT_EQ(0, String_CompareTo("", "", kScCaseInsensitive));
    EXPECT_EQ(-1, String_CompareTo("a", "b", kScCaseInsensitive));
    EXPECT_EQ('c', String_CompareTo("abc", "ab", kScCaseInsensitive));
    EXPECT_EQ(-1, String_CompareTo("\xC3\x84", "\xC3\xA5", kScCaseInsensitive));
    EXPECT_EQ(0x20AC - 0xE9, String_CompareTo("\xE2\x82\xAC", "\xC3\x89", kScCaseInsensitive));
}

TEST_F(ScriptText, CompareToWithoutCaseOfMalformedText)
{
    EXPECT_EQ(0, String_CompareTo("\xC1\x81", "a", kScCaseInsensitive));
    EXPECT_EQ(0, String_CompareTo("\xC3"
                                  "A",
                                  "^a", kScCaseInsensitive));
    EXPECT_EQ(0, String_CompareTo("a\x80"
                                  "b",
                                  "a", kScCaseInsensitive));
    EXPECT_EQ(0, String_CompareTo("\xED\xA0\x80", "\xEF\xBF\xBD", kScCaseInsensitive));
    EXPECT_EQ(0, String_CompareTo("\xFF", "^", kScCaseInsensitive));
    EXPECT_EQ(0, String_CompareTo("\xA9", ")", kScCaseInsensitive));
}

TEST_F(ScriptText, StartsWithAndEndsWithWithoutCase)
{
    EXPECT_EQ(1, String_StartsWith("\xC3\x84"
                                   "BCdef",
                                   "\xC3\xA4"
                                   "bc",
                                   kScCaseInsensitive));
    EXPECT_EQ(1, String_StartsWith("x", "", kScCaseInsensitive));
    EXPECT_EQ(0, String_StartsWith("ab", "abc", kScCaseInsensitive));
    EXPECT_EQ(0, String_StartsWith("\xC3\x84", "\xC3\xA4\xC3\xA4", kScCaseInsensitive));
    EXPECT_EQ(1, String_StartsWith("\xC1\x81"
                                   "bc",
                                   "ab", kScCaseInsensitive));

    EXPECT_EQ(1, String_EndsWith(Str("xyz\xC3\x84"), "\xC3\xA4", kScCaseInsensitive));
    EXPECT_EQ(1, String_EndsWith(Str("xyz"), "", kScCaseInsensitive));
    EXPECT_EQ(0, String_EndsWith(Str("ab"), "xab", kScCaseInsensitive));
    EXPECT_EQ(0, String_EndsWith(Str("xA"), "\xC1\x81", kScCaseInsensitive));
    EXPECT_EQ(1, String_EndsWith(Str("\xC1\x81"), "a\x80", kScCaseInsensitive));
}

TEST_F(ScriptText, ReplaceWithoutCaseFindsUnicodeCase)
{
    const char *bye = String_Replace(Str("Hello \xC3\x84 hello"), "HELLO", "Bye", kScCaseInsensitive);
    EXPECT_STREQ("Bye \xC3\x84 Bye", bye);
    EXPECT_EQ(9, String_GetLength(bye));
    EXPECT_STREQ("xxx", String_Replace(Str("\xC3\x84\xC3\xA4\xC3\x84"), "\xC3\xA4", "x", kScCaseInsensitive));
    EXPECT_STREQ("a\xE2\x82\xAC"
                 "a",
                 String_Replace(Str("aXa"), "x", "\xE2\x82\xAC", kScCaseInsensitive));
    const char *sensitive = String_Replace(Str("a\xC1\x81"), "\xC1\x81", "b", kScCaseSensitive);
    EXPECT_STREQ("ab", sensitive);
    EXPECT_EQ(2, String_GetLength(sensitive));
}

TEST_F(ScriptText, ReplaceWithoutCaseOfMalformedText)
{
    // The match is as long in bytes as the text looked for
    const char *overlong = String_Replace(Str("\xC1\x81"
                                              "b"),
                                          "ab", "Z", kScCaseInsensitive);
    EXPECT_STREQ("Zb", overlong);
    EXPECT_EQ(1, String_GetLength(overlong));
    // The search steps by the length a lead byte announces: 0xFF steps over seven bytes
    const char *ff = Str("a\xFF"
                         "bcdefghijk");
    EXPECT_EQ(ff, String_Replace(ff, "c", "X", kScCaseInsensitive));
    EXPECT_STREQ("a\xFF"
                 "bcdefghiXk",
                 String_Replace(ff, "j", "X", kScCaseInsensitive));
}

TEST_F(ScriptText, LowerCaseAndUpperCaseMapUnicodeCase)
{
    EXPECT_STREQ(
        "hello \xC3\xA4\xC3\xB6\xC3\xBC \xCF\x83\xCE\xB1\xCF\x83 \xD0\xB6\xD1\x91 \xC4\x81",
        String_LowerCase(Str("HELLO \xC3\x84\xC3\x96\xC3\x9C \xCE\xA3\xCE\x91\xCE\xA3 \xD0\x96\xD0\x81 \xC4\x80")));
    EXPECT_STREQ("HELLO \xC3\x84\xC3\x96 \xCE\xA3\xCE\x91 \xD0\x96\xD0\x81 \xC4\x80 \xC5\xB8",
                 String_UpperCase(Str("hello \xC3\xA4\xC3\xB6 \xCF\x83\xCE\xB1 \xD0\xB6\xD1\x91 \xC4\x81 \xC3\xBF")));
    EXPECT_STREQ("\xE2\x82\xAC\xF0\x9F\x98\x80", String_LowerCase(Str("\xE2\x82\xAC\xF0\x9F\x98\x80")));
    EXPECT_STREQ("", String_UpperCase(Str("")));

    // A mapping to a shorter form moves the rest of the text; the byte length recorded stays
    const char *lower = String_LowerCase(Str("\xC4\xB0"
                                             "X"));
    EXPECT_STREQ("ix", lower);
    EXPECT_EQ(2, String_GetLength(lower));
    EXPECT_EQ(3u, ByteLength(lower));
    EXPECT_STREQ("IX", String_UpperCase(Str("\xC4\xB1"
                                            "x")));
    EXPECT_STREQ("S", String_UpperCase(Str("\xC5\xBF")));
}

TEST_F(ScriptText, LowerCaseAndUpperCaseOfMalformedText)
{
    const char *lower = String_LowerCase(Str("\xC1\x81"
                                             "B"));
    EXPECT_STREQ("ab", lower);
    EXPECT_EQ(3u, ByteLength(lower));
    // The mapping steps by the length a lead byte announces: the byte after a broken lead byte is passed over
    EXPECT_STREQ("\xC3"
                 "Ab",
                 String_LowerCase(Str("\xC3"
                                      "AB")));
    EXPECT_STREQ("\xC3"
                 "aB",
                 String_UpperCase(Str("\xC3"
                                      "ab")));
    EXPECT_STREQ("\xED\xA0\x80"
                 "a",
                 String_LowerCase(Str("\xED\xA0\x80"
                                      "A")));
    EXPECT_STREQ("\xA9"
                 "a",
                 String_LowerCase(Str("\xA9"
                                      "A")));
    EXPECT_STREQ("AB", String_UpperCase(Str("\xC1\xA1"
                                            "b")));
}

TEST_F(ScriptText, IndexOfCountsCharacters)
{
    const char *mixed = Str(kMixed);
    EXPECT_EQ(2, String_IndexOf(mixed, "\xE2\x82\xAC", true, 0, 0));
    EXPECT_EQ(4, String_IndexOf(mixed, "b", true, 0, 0));
    EXPECT_EQ(-1, String_IndexOf(mixed, "x", true, 0, 0));
    EXPECT_EQ(1, String_IndexOf(Str("\xC3\x84"
                                    "BC"),
                                "bc", false, 0, 0));
    EXPECT_EQ(0, String_IndexOf(Str("\xC3\x84"
                                    "BC"),
                                "\xC3\xA4", false, 0, 0));
    const char *twice = Str("a\xC3\xA9"
                            "a\xC3\xA9");
    EXPECT_EQ(3, String_IndexOf(twice, "\xC3\xA9", false, 2, 0));
    EXPECT_EQ(1, String_IndexOf(twice, "\xC3\x89", false, 0, 2));
    EXPECT_EQ(-1, String_IndexOf(twice, "\xC3\x89", true, 0, 0));
    EXPECT_EQ(0, String_IndexOf(Str("\xCE\xA3\xCE\x91\xCE\xA3"), "\xCF\x83", false, 0, 0));
    // With a start index and a count that ends before the text does, the end of the range is found from the start
    // and then taken as an offset from the text's beginning: the range searched is not the one asked for
    const char *abc = Str("abcabc");
    EXPECT_EQ(5, String_IndexOf(abc, "c", true, 3, 1));
    EXPECT_EQ(-1, String_IndexOf(Str("xabcd"), "c", true, 1, 3));
}

TEST_F(ScriptText, IndexOfMalformedText)
{
    EXPECT_EQ(1, String_IndexOf(Str("\xC1\x81"
                                    "b"),
                                "b", true, 0, 0));
    const char *broken = Str("\xC3"
                             "AB");
    EXPECT_EQ(2, String_IndexOf(broken, "b", false, 0, 0));
    EXPECT_EQ(-1, String_IndexOf(broken, "a", false, 0, 0));
}

TEST_F(ScriptText, JoinAndAppendCountTheAddedText)
{
    DynObjectRef abc = DynamicArrayHelpers::CreateStringArray(std::vector<const char *>{"a", "b", "c"});
    const char *joined = String_Join(abc.Obj(), "\xC3\xA9");
    EXPECT_STREQ("a\xC3\xA9"
                 "b\xC3\xA9"
                 "c",
                 joined);
    EXPECT_EQ(5, String_GetLength(joined));
    DynObjectRef xy = DynamicArrayHelpers::CreateStringArray(std::vector<const char *>{"x", "y"});
    const char *overlong = String_Join(xy.Obj(), "\xC1\x81");
    EXPECT_STREQ("x\xC1\x81"
                 "y",
                 overlong);
    EXPECT_EQ(3, String_GetLength(overlong));
    const char *lead_at_end = String_Join(xy.Obj(), "\xC3");
    EXPECT_STREQ("x\xC3"
                 "y",
                 lead_at_end);
    EXPECT_EQ(3, String_GetLength(lead_at_end));

    const char *appended = String_Append(Str("x"), "\xC3\xA9\xE2\x82\xAC");
    EXPECT_STREQ("x\xC3\xA9\xE2\x82\xAC", appended);
    EXPECT_EQ(3, String_GetLength(appended));
    const char *broken = String_Append(Str("a"), "\xC3"
                                                 "b");
    EXPECT_STREQ("a\xC3"
                 "b",
                 broken);
    EXPECT_EQ(3, String_GetLength(broken));
    // The appended text ends at a character that reads as 0
    const char *cut = String_Append(Str("x"), "a\x80"
                                              "b");
    EXPECT_STREQ("xa", cut);
    EXPECT_EQ(2, String_GetLength(cut));
}

namespace
{

class TextParserTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _dict.GetWords()["look"] = 1;
        _dict.GetWords()["get"] = 2;
        _dict.GetWords()["apple"] = 3;
        _dict.GetWords()["red apple"] = 4;
        _parser = CreateTextParser(&_dict, true, "");
    }

    // Parses text as the player's input; false if the parser refused it
    bool Parse(const char *text, ITextParser::ParsedSentence &words, String *bad_word = nullptr)
    {
        words.clear();
        return _parser->ParseSentence(text, words, 20, bad_word);
    }

    WordsDictionary _dict;
    std::unique_ptr<ITextParser> _parser;
};

} // namespace

TEST_F(TextParserTest, ReadsWordsOfUnicodeText)
{
    ITextParser::ParsedSentence words;
    ASSERT_TRUE(Parse("look", words));
    EXPECT_EQ((ITextParser::ParsedSentence{1}), words);
    ASSERT_TRUE(Parse("  GET Red   apple", words));
    EXPECT_EQ((ITextParser::ParsedSentence{2, 4}), words);
    // White space at the end reads up to the terminator, which is not a word character
    EXPECT_FALSE(Parse("look ", words));
    String bad_word;
    ASSERT_TRUE(Parse("look xyzzy", words, &bad_word));
    EXPECT_EQ((ITextParser::ParsedSentence{1, WordsDictionary::INVALIDWORD}), words);
    EXPECT_STREQ("xyzzy", bad_word.GetCStr());
}

TEST_F(TextParserTest, RefusesCharactersThatAreNotPartOfWords)
{
    // U+00AB, U+20AC and U+1F600 are neither white space nor letters
    ITextParser::ParsedSentence words;
    EXPECT_FALSE(Parse("look \xC2\xAB", words));
    EXPECT_FALSE(Parse("look\xE2\x82\xAC", words));
    EXPECT_FALSE(Parse("look \xF0\x9F\x98\x80 apple", words));
    EXPECT_FALSE(Parse("look!", words));
}
