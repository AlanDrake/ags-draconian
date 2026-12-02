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
#include "util/string_utils.h"

#include <cctype>
#include <cerrno>
#include <cstring>
#include <cwchar>
#include <regex>
#include <string>
#include <type_traits>

#include "platform/platform.h"
#include "util/math.h"
#include "util/stream.h"
#include "util/string_compat.h"
#include "util/utf8.h"

using namespace AGS::Common;

namespace AGS
{
namespace Common
{

int StrUtil::LexographicalCompare(const String &s1, const String &s2, const char *locale_name)
{
    try
    {
        const auto loc = (locale_name && *locale_name) ? std::locale(locale_name) : std::locale();
        const auto &fac_c = std::use_facet<std::collate<char>>(loc);
        return fac_c.compare(s1.GetCStr(), s1.GetCStr() + s1.GetLength(), s2.GetCStr(), s2.GetCStr() + s2.GetLength());
    }
    catch (const std::runtime_error &)
    {
        return s1.Compare(s2);
    }
}

int StrUtil::LexographicalCompareNoCase(const String &s1, const String &s2, const char *locale_name)
{
    try
    {
        // TODO: find out if there's a way to avoid allocating lowercase strings,
        // and do collation over original strings instead (does C++ stdlib support that?)
        const String s1lower = s1.LowerUTF8();
        const String s2lower = s2.LowerUTF8();
        const auto loc = (locale_name && *locale_name) ? std::locale(locale_name) : std::locale();
        const auto &fac_c = std::use_facet<std::collate<char>>(loc);
        return fac_c.compare(s1lower.GetCStr(), s1lower.GetCStr() + s1lower.GetLength(), s2lower.GetCStr(),
                             s2lower.GetCStr() + s2lower.GetLength());
    }
    catch (const std::runtime_error &)
    {
        return Utf8::StrCmpNoCase(s1.GetCStr(), s2.GetCStr());
    }
}

std::unique_ptr<IStrCmp> StrUtil::GetStrCmpImplFor(bool unicode, bool nocase, const char *locale_name)
{
    // NOTE: locale_aware only makes sense in unicode mode
    const bool locale_aware = locale_name != nullptr;
    if (unicode)
    {
        if (nocase)
            return std::unique_ptr<IStrCmp>(locale_aware ? (IStrCmp *)new StrCmpLexographicalNoCase(locale_name)
                                                         : new StrCmpUtf8NoCase());
        else
            return std::unique_ptr<IStrCmp>(locale_aware ? (IStrCmp *)new StrCmpLexographical(locale_name)
                                                         : new StrCmpDirect());
    }
    else
    {
        if (nocase)
            return std::unique_ptr<IStrCmp>(new StrCmpNoCase());
        else
            return std::unique_ptr<IStrCmp>(new StrCmpDirect());
    }
}

String StrUtil::IntToString(int val)
{
    return String::FromFormat("%d", val);
}

inline int StringToIntImpl(const String &s, int radix, int def_val)
{
    if (s.IsEmpty())
        return def_val;
    char *stop_ptr;
    int val = strtol(s.GetCStr(), &stop_ptr, radix);
    return (stop_ptr == s.GetCStr() + s.GetLength()) ? val : def_val;
}

int StrUtil::StringToInt(const String &s, int def_val)
{
    return StringToIntImpl(s, 0, def_val);
}

int StrUtil::StringToIntHex(const String &s, int def_val)
{
    return StringToIntImpl(s, 16, def_val);
}

StrUtil::ConversionError StrUtil::StringToInt(const String &s, int &val, int def_val)
{
    val = def_val;
    if (s.IsEmpty())
        return StrUtil::kFailed;
    char *stop_ptr;
    errno = 0;
    long lval = strtol(s.GetCStr(), &stop_ptr, 0);
    if (stop_ptr != s.GetCStr() + s.GetLength())
        return StrUtil::kFailed;
    if (lval > INT_MAX || lval < INT_MIN || errno == ERANGE)
        return StrUtil::kOutOfRange;
    val = static_cast<int>(lval);
    return StrUtil::kNoError;
}

int64_t StrUtil::StringToInt64(const String &s, int64_t def_val)
{
    if (s.IsEmpty())
        return def_val;
    char *stop_ptr;
    int64_t val = strtoll(s.GetCStr(), &stop_ptr, 0);
    return (stop_ptr == s.GetCStr() + s.GetLength()) ? val : def_val;
}

float StrUtil::StringToFloat(const String &s, float def_val)
{
    if (s.IsEmpty())
        return def_val;
    char *stop_ptr;
    float val = strtof(s.GetCStr(), &stop_ptr);
    return (stop_ptr == s.GetCStr() + s.GetLength()) ? val : def_val;
}

String StrUtil::WildcardToRegex(const String &wildcard)
{
    // https://stackoverflow.com/questions/40195412/c11-regex-search-for-exact-string-escape
    // matches any characters that need to be escaped in RegEx
    std::regex esc{R"([-[\]{}()*+?.,\^$|#\s])"};
    std::string sanitized = std::regex_replace(wildcard.GetCStr(), esc, R"(\$&)");
    // convert (now escaped) wildcard "\\*" and "\\?" into ".*" and "." respectively
    String pattern(sanitized.c_str());
    pattern.Replace("\\*", ".*");
    pattern.Replace("\\?", ".");
    return pattern;
}

// Appends a character code given by a numeric escape; codes above 127 as UTF-8
static void AppendCharCode(std::string &out, int code)
{
    char buf[Utf8::UtfSz];
    out.append(buf, Utf8::SetChar(code, buf, sizeof(buf)));
}

String StrUtil::Unescape(const String &s, bool keep_unknown)
{
    const size_t at = s.FindChar('\\');
    if (at == String::NoIndex)
    {
        return s; // no unescaping necessary, return original string
    }
    const char *text = s.GetCStr();
    const size_t len = s.GetLength();
    std::string out;
    out.reserve(len); // a sequence is never shorter than what it stands for
    out.append(text, at);
    for (size_t i = at; i < len; ++i)
    {
        char c = text[i];
        if (c != '\\' || i + 1 >= len)
        {
            out.push_back(c); // a backslash at the end stays
            continue;
        }
        c = text[++i];
        switch (c)
        {
        case 'a': out.push_back('\a'); continue;
        case 'b': out.push_back('\b'); continue;
        case 'e': out.push_back(27); continue;
        case 'f': out.push_back('\f'); continue;
        case 'n': out.push_back('\n'); continue;
        case 'r': out.push_back('\r'); continue;
        case 't': out.push_back('\t'); continue;
        case 'v': out.push_back('\v'); continue;
        case '\\':
        case '\'':
        case '\"':
        case '\?': out.push_back(c); continue;
        default: break;
        }
        const size_t seq_at = i;
        int code = 0;
        if (c >= '0' && c < '8')
        {
            // up to 3 octal digits, max value 255
            code = c - '0';
            for (int n = 0; n < 2 && i + 1 < len; ++n)
            {
                const int digit = text[i + 1] - '0';
                if (digit < 0 || digit >= 8 || code * 8 + digit > 255)
                {
                    break;
                }
                code = code * 8 + digit;
                ++i;
            }
        }
        else if (c == 'x')
        {
            // up to 2 hex digits
            for (int n = 0; n < 2 && i + 1 < len && isxdigit(static_cast<unsigned char>(text[i + 1])); ++n)
            {
                const char h = static_cast<char>(tolower(static_cast<unsigned char>(text[++i])));
                code = code * 16 + (h <= '9' ? h - '0' : h - 'a' + 10);
            }
        }
        if (code > 0)
        {
            AppendCharCode(out, code);
            continue;
        }
        // not a sequence we know
        i = seq_at;
        if (keep_unknown)
        {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return String(out.data(), out.size());
}

String StrUtil::Escape(const String &s)
{
    String result;
    for (size_t i = 0; i < s.GetLength(); ++i)
    {
        const char c = s[i];
        switch (c)
        {
        case '\\': result.Append("\\\\"); continue;
        case '"': result.Append("\\\""); continue;
        case '\a': result.Append("\\a"); continue;
        case '\b': result.Append("\\b"); continue;
        case '\f': result.Append("\\f"); continue;
        case '\n': result.Append("\\n"); continue;
        case '\r': result.Append("\\r"); continue;
        case '\t': result.Append("\\t"); continue;
        case '\v': result.Append("\\v"); continue;
        default: break;
        }
        if (static_cast<unsigned char>(c) < ' ')
        {
            result.AppendFmt("\\%03o", static_cast<unsigned char>(c));
        }
        else
        {
            result.AppendChar(c);
        }
    }
    return result;
}

String StrUtil::EscapeUnescapedQuotes(const String &s)
{
    if (s.FindChar('"') == String::NoIndex)
    {
        return s;
    }
    String result;
    int backslashes = 0;
    for (size_t i = 0; i < s.GetLength(); ++i)
    {
        const char c = s[i];
        if (c == '"' && (backslashes % 2) == 0)
        {
            result.AppendChar('\\');
        }
        backslashes = (c == '\\') ? backslashes + 1 : 0;
        result.AppendChar(c);
    }
    return result;
}

String StrUtil::ReadString(Stream *in)
{
    // a negative length, which only a damaged file has, is an empty string: as a size_t it asked for a buffer that the
    // size of its header made wrap around (String::Create)
    const int32_t len = in->ReadInt32();
    if (len > 0)
        return String::FromStreamCount(in, static_cast<size_t>(len));
    return String();
}

void StrUtil::SkipString(Stream *in)
{
    const int32_t len = in->ReadInt32();
    if (len > 0)
        in->Seek(len);
}

void StrUtil::WriteString(const String &s, Stream *out)
{
    size_t len = s.GetLength();
    len = std::min<size_t>(len, UINT32_MAX);
    out->WriteInt32(static_cast<uint32_t>(len));
    if (len > 0)
        out->Write(s.GetCStr(), len);
}

void StrUtil::WriteString(const char *cstr, Stream *out)
{
    size_t len = strlen(cstr);
    len = std::min<size_t>(len, UINT32_MAX);
    out->WriteInt32(static_cast<uint32_t>(len));
    if (len > 0)
        out->Write(cstr, len);
}

void StrUtil::WriteString(const char *cstr, size_t len, Stream *out)
{
    len = std::min<size_t>(len, UINT32_MAX);
    out->WriteInt32(static_cast<uint32_t>(len));
    if (len > 0)
        out->Write(cstr, len);
}

void StrUtil::WriteFixedString(const String &s, size_t len, Stream *out)
{
    if (!out || len == 0)
        return;

    // truncate and pad using raw bytes
    const String tmp = s.Left(len);
    if (!tmp.IsEmpty())
        out->Write(tmp.GetCStr(), tmp.GetLength());
    out->WriteByteCount(0, len - tmp.GetLength());
}

void StrUtil::WriteFixedString(const char *cstr, size_t len, Stream *out)
{
    WriteFixedString(String::Wrapper(cstr), len, out);
}


String StrUtil::ReadCStr(Stream *in, size_t buf_limit)
{
    return String::FromStream(in, buf_limit);
}

void StrUtil::ReadCStr(char *buf, Stream *in, size_t buf_limit)
{
    if (buf_limit == 0)
    {
        while (in->ReadByte() > 0)
            ;
        return;
    }

    auto ptr = buf;
    auto last = buf + buf_limit - 1;
    for (;;)
    {
        if (ptr >= last)
        {
            *ptr = 0;
            while (in->ReadByte() > 0)
                ; // must still read until 0
            break;
        }

        auto ichar = in->ReadByte();
        if (ichar <= 0)
        {
            *ptr = 0;
            break;
        }
        *ptr = static_cast<char>(ichar);
        ptr++;
    }
}

void StrUtil::ReadCStrCount(char *buf, Stream *in, size_t count)
{
    in->Read(buf, count);
    buf[count - 1] = 0; // for safety
}

std::string StrUtil::ReadCStrAsStdString(Stream *in)
{
    char buf[1024];
    ReadCStr(buf, in, sizeof(buf));
    return buf;
}

void StrUtil::WriteCStr(const char *cstr, Stream *out)
{
    if (cstr)
        out->Write(cstr, strlen(cstr) + 1);
    else
        out->WriteByte(0);
}

void StrUtil::WriteCStr(const String &s, Stream *out)
{
    out->Write(s.GetCStr(), s.GetLength() + 1);
}

void StrUtil::ReadStringMap(StringMap &map, Stream *in)
{
    size_t count = in->ReadInt32();
    for (size_t i = 0; i < count; ++i)
    {
        String key = StrUtil::ReadString(in);
        String value = StrUtil::ReadString(in);
        map.insert(std::make_pair(key, value));
    }
}

void StrUtil::WriteStringMap(const StringMap &map, Stream *out)
{
    out->WriteInt32(static_cast<uint32_t>(map.size()));
    for (const auto &kv : map)
    {
        StrUtil::WriteString(kv.first, out);
        StrUtil::WriteString(kv.second, out);
    }
}

std::pair<String, String> StrUtil::GetKeyValue(const String &s, char key_val_separator)
{
    String key, value;
    const auto at = s.FindChar(key_val_separator);
    if (at != String::NoIndex)
    {
        key = s.Left(at);
        key.Trim();
        value = s.Mid(at + 1);
        value.Trim();
    }
    else
    {
        key = s;
        key.Trim();
    }
    return std::make_pair(key, value);
}

std::vector<String> StrUtil::SplitPreservingDoublequoted(const String &s, char separator)
{
    if (s.IsEmpty())
    {
        return std::vector<String>{""};
    }
    if (separator == '\"')
    {
        return s.Split(separator);
    }

    std::vector<String> result;
    bool inside_quotes = false;
    size_t begin_at = 0u;
    for (size_t i = 0u; i < s.GetLength(); ++i)
    {
        char c = s[i];
        if (c == '\"')
        {
            inside_quotes = !inside_quotes;
        }
        else if (c == separator)
        {
            if (!inside_quotes)
            {
                result.push_back(s.Mid(begin_at, i - begin_at));
                begin_at = i + 1u;
            }
        }
    }
    // Append last section (it may be empty if separator was a last character)
    result.push_back(s.Mid(begin_at, s.GetLength() - begin_at));
    return result;
}

// Where wchar_t has 16 bits (Windows) wide strings are UTF-16: a character above U+FFFF is a pair
// of surrogates there, while UTF-8 has it as one sequence of four bytes.
#if WCHAR_MAX <= 0xFFFF
#define AGS_WCHAR_IS_UTF16 (1)
#else
#define AGS_WCHAR_IS_UTF16 (0)
#endif

size_t StrUtil::ConvertUtf8ToWstr(const char *mbstr, wchar_t *out_wcstr, size_t out_sz)
{
    if (out_sz == 0)
    {
        return 0; // no output space
    }
    size_t len = 0;
    while (*mbstr && (len + 1 < out_sz))
    {
        Utf8::Rune r;
        const size_t mb_sz = Utf8::GetChar(mbstr, Utf8::UtfSz, &r);
        if (mb_sz == 0)
        {
            break;
        }
#if AGS_WCHAR_IS_UTF16
        if (r > 0xFFFF)
        {
            if (len + 2 >= out_sz)
            {
                break; // no space for the pair
            }
            out_wcstr[len++] = static_cast<wchar_t>(0xD800 + ((r - 0x10000) >> 10));
            r = 0xDC00 + ((r - 0x10000) & 0x3FF);
        }
#endif
        out_wcstr[len++] = static_cast<wchar_t>(r);
        mbstr += mb_sz;
    }
    out_wcstr[len] = 0;
    return len;
}

size_t StrUtil::ConvertUtf8ToWstr(const char *mbstr, std::vector<wchar_t> &out_wcstr)
{
    // No more wchars than bytes: a sequence of four bytes makes a pair in UTF-16
    out_wcstr.resize(strlen(mbstr) + 1);
    return ConvertUtf8ToWstr(mbstr, out_wcstr.data(), out_wcstr.size());
}

size_t StrUtil::ConvertWstrToUtf8(const wchar_t *wcstr, char *out_mbstr, size_t out_sz)
{
    if (out_sz == 0)
    {
        return 0; // no output space
    }
    size_t len = 0;
    while (*wcstr)
    {
        // A code unit as the unsigned number it is: wchar_t is signed where it has 32 bits
        Utf8::Rune r = static_cast<Utf8::Rune>(static_cast<std::make_unsigned<wchar_t>::type>(*wcstr++));
#if AGS_WCHAR_IS_UTF16
        if ((r >= 0xD800) && (r <= 0xDBFF) && (*wcstr >= 0xDC00) && (*wcstr <= 0xDFFF))
        {
            r = 0x10000 + ((r - 0xD800) << 10) + (static_cast<Utf8::Rune>(*wcstr++) - 0xDC00);
        }
#endif
        const size_t mb_sz = Utf8::SetChar(r, out_mbstr + len, out_sz - len - 1);
        if (mb_sz == 0)
        {
            break; // no space left
        }
        len += mb_sz;
    }
    out_mbstr[len] = 0;
    return len;
}

size_t StrUtil::ConvertWstrToUtf8(const wchar_t *wcstr, std::vector<char> &out_mbstr)
{
    out_mbstr.resize(wcslen(wcstr) * Utf8::UtfSz + 1);
    return ConvertWstrToUtf8(wcstr, out_mbstr.data(), out_mbstr.size());
}

std::unique_ptr<char[]> StrUtil::Duplicate(const char *cstr)
{
    size_t len = strlen(cstr);
    std::unique_ptr<char[]> buf(new char[len + 1]);
    memcpy(buf.get(), cstr, len + 1);
    return buf;
}

std::unique_ptr<char[]> StrUtil::Substring(const char *cstr, size_t start, size_t length)
{
    size_t src_len = strlen(cstr);
    start = std::min(start, src_len);
    length = std::min(length, src_len - start);
    std::unique_ptr<char[]> buf(new char[length + 1]);
    memcpy(buf.get(), cstr + start, length);
    buf[length] = 0;
    return buf;
}

String StrUtil::ApplyTextDirection(const String &text, bool default_rtl)
{
    const Utf8::Rune LRE = 0x202A;
    const Utf8::Rune RLE = 0x202B;

    // We may only cut control characters, but not add any new ones,
    // therefore we allocate a buffer which is at least as large as the input.
    // NOTE: we don't allocate a buffer unless meet control chars (or RTL section);
    // in case whole string is LTR, we just return original string.
    char *dst_buf = nullptr;

    bool is_rtl = default_rtl;
    const char *src_ptr = text.GetCStr();
    const char *sec_begin = src_ptr;
    char *dst_ptr = nullptr;
    for (Utf8::Rune r = Utf8::RuneInvalid; r != 0;)
    {
        size_t c_len = Utf8::GetChar(src_ptr, Utf8::UtfSz, &r);

        if (is_rtl)
        {
            // Right-to-left section goes until a LRE control char or end of string
            if (r == LRE || r == 0)
            {
                if (!dst_buf)
                {
                    dst_buf = new char[text.GetLength() + 1];
                    dst_ptr = dst_buf;
                }

                // RTL section is copied char by char in reverse direction
                // TODO: pick this out to a separate helper function?
                const char *copy_from = src_ptr, *copy_to;
                do
                {
                    copy_to = copy_from;
                    copy_from = Utf8::BackOneChar(copy_to, sec_begin);
                    size_t copy_len = copy_to - copy_from;
                    memcpy(dst_ptr, copy_from, copy_len);
                    dst_ptr += copy_len;
                } while (copy_from != sec_begin);
                is_rtl = false;
                sec_begin = src_ptr + c_len;
            }
        }
        else
        {
            // Left-to-right section goes until a LRE control char or end of string
            if (r == RLE || r == 0)
            {
                // Optimization: if we reached end of string without seeing any control chars,
                // then just return the original string as-is.
                if (r == 0 && (sec_begin == text.GetCStr()))
                    return text;

                if (!dst_buf)
                {
                    dst_buf = new char[text.GetLength() + 1];
                    dst_ptr = dst_buf;
                }

                // LTR section is copied plainly as a sequence of bytes
                size_t sec_length = src_ptr - sec_begin;
                memcpy(dst_ptr, sec_begin, sec_length);
                dst_ptr += sec_length;
                is_rtl = true;
                sec_begin = src_ptr + c_len;
            }
        }
        src_ptr += c_len;
    }
    *dst_ptr = 0;
    return String(dst_buf);
}

static bool TryUTF8LocaleName(const String &try_name, String &got_name)
{
    try
    {
        auto locale = std::locale(try_name.GetCStr());
        got_name = locale.name();
        return true;
    }
    catch (const std::runtime_error &)
    {
    }
    return false;
}

String StrUtil::FindCompatibleUTF8LocaleName(const String &lang_name)
{
    if (lang_name.IsEmpty())
        return "";

    String locale_name = lang_name;
    locale_name.Replace('-', '_');
    // Try several suffix variants which are commonly supported by the C++ runtime libs
    String try_locale = String::FromFormat("%s.utf8", locale_name.GetCStr());
    String got_locale;
    if (TryUTF8LocaleName(try_locale, got_locale))
        return got_locale;
    try_locale = String::FromFormat("%s.utf-8", locale_name.GetCStr());
    if (TryUTF8LocaleName(try_locale, got_locale))
        return got_locale;
    try_locale = String::FromFormat("%s.UTF8", locale_name.GetCStr());
    if (TryUTF8LocaleName(try_locale, got_locale))
        return got_locale;
    try_locale = String::FromFormat("%s.UTF-8", locale_name.GetCStr());
    if (TryUTF8LocaleName(try_locale, got_locale))
        return got_locale;
    return "";
}

// References:
// https://en.wikipedia.org/wiki/Base64
// https://stackoverflow.com/questions/180947/base64-decode-snippet-in-c
static const char *Base64Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

String base64_encode(const void *addr, size_t input_size)
{
    const uint8_t *bytes = static_cast<const uint8_t *>(addr);
    String out;
    int val = 0, valb = -6;
    for (size_t i = 0; i < input_size; ++i)
    {
        uint8_t c = bytes[i];
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0)
        {
            out.AppendChar(Base64Alphabet[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6)
    {
        out.AppendChar(Base64Alphabet[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (out.GetLength() % 4)
    {
        out.AppendChar('=');
    }
    return out;
}

void base64_decode(const String &input, std::vector<uint8_t> &out)
{
    out.clear();
    int value = 0, bits = -8;
    for (size_t i = 0; i < input.GetLength(); ++i)
    {
        const unsigned char c = static_cast<unsigned char>(input[i]);
        const int digit = c >= 'A' && c <= 'Z'   ? c - 'A'
                          : c >= 'a' && c <= 'z' ? c - 'a' + 26
                          : c >= '0' && c <= '9' ? c - '0' + 52
                          : c == '+'             ? 62
                          : c == '/'             ? 63
                                                 : -1;
        if (digit < 0)
        {
            continue; // padding, line breaks
        }
        value = ((value << 6) | digit) & 0xFFFFFF;
        bits += 6;
        if (bits >= 0)
        {
            out.push_back(static_cast<uint8_t>((value >> bits) & 0xff));
            bits -= 8;
        }
    }
}

} // namespace Common
} // namespace AGS

// Defined here rather than in utf8.h, which much of the tree includes: the table is large
Utf8::Rune Utf8::ToUpper(Rune c)
{
    if ((c >= 97 && c <= 122) || (c >= 224 && c <= 246) || (c >= 248 && c <= 254) || (c >= 945 && c <= 961) ||
        (c >= 963 && c <= 971) || (c >= 1072 && c <= 1103))
        return c + -32;
    if ((c >= 598 && c <= 599))
        return c + -205;
    if ((c >= 650 && c <= 651))
        return c + -217;
    if ((c >= 941 && c <= 943))
        return c + -37;
    if ((c >= 973 && c <= 974))
        return c + -63;
    if ((c >= 1105 && c <= 1116) || (c >= 1118 && c <= 1119))
        return c + -80;
    if ((c >= 1377 && c <= 1414))
        return c + -48;
    if ((c >= 7936 && c <= 7943) || (c >= 7952 && c <= 7957) || (c >= 7968 && c <= 7975) || (c >= 7984 && c <= 7991) ||
        (c >= 8000 && c <= 8005) || (c >= 8032 && c <= 8039) || (c >= 8064 && c <= 8071) || (c >= 8080 && c <= 8087) ||
        (c >= 8096 && c <= 8103) || (c >= 8112 && c <= 8113) || (c >= 8144 && c <= 8145) || (c >= 8160 && c <= 8161))
        return c + 8;
    if ((c >= 8048 && c <= 8049))
        return c + 74;
    if ((c >= 8050 && c <= 8053))
        return c + 86;
    if ((c >= 8054 && c <= 8055))
        return c + 100;
    if ((c >= 8056 && c <= 8057))
        return c + 128;
    if ((c >= 8058 && c <= 8059))
        return c + 112;
    if ((c >= 8060 && c <= 8061))
        return c + 126;
    if ((c >= 8560 && c <= 8575))
        return c + -16;
    if ((c >= 9424 && c <= 9449))
        return c + -26;

    switch (c)
    {
    case 255: return c + 121;
    case 257:
    case 259:
    case 261:
    case 263:
    case 265:
    case 267:
    case 269:
    case 271:
    case 273:
    case 275:
    case 277:
    case 279:
    case 281:
    case 283:
    case 285:
    case 287:
    case 289:
    case 291:
    case 293:
    case 295:
    case 297:
    case 299:
    case 301:
    case 303:
    case 307:
    case 309:
    case 311:
    case 314:
    case 316:
    case 318:
    case 320:
    case 322:
    case 324:
    case 326:
    case 328:
    case 331:
    case 333:
    case 335:
    case 337:
    case 339:
    case 341:
    case 343:
    case 345:
    case 347:
    case 349:
    case 351:
    case 353:
    case 355:
    case 357:
    case 359:
    case 361:
    case 363:
    case 365:
    case 367:
    case 369:
    case 371:
    case 373:
    case 375:
    case 378:
    case 380:
    case 382:
    case 387:
    case 389:
    case 392:
    case 396:
    case 402:
    case 409:
    case 417:
    case 419:
    case 421:
    case 424:
    case 429:
    case 432:
    case 436:
    case 438:
    case 441:
    case 445:
    case 453:
    case 456:
    case 459:
    case 462:
    case 464:
    case 466:
    case 468:
    case 470:
    case 472:
    case 474:
    case 476:
    case 479:
    case 481:
    case 483:
    case 485:
    case 487:
    case 489:
    case 491:
    case 493:
    case 495:
    case 498:
    case 501:
    case 507:
    case 509:
    case 511:
    case 513:
    case 515:
    case 517:
    case 519:
    case 521:
    case 523:
    case 525:
    case 527:
    case 529:
    case 531:
    case 533:
    case 535:
    case 995:
    case 997:
    case 999:
    case 1001:
    case 1003:
    case 1005:
    case 1007:
    case 1121:
    case 1123:
    case 1125:
    case 1127:
    case 1129:
    case 1131:
    case 1133:
    case 1135:
    case 1137:
    case 1139:
    case 1141:
    case 1143:
    case 1145:
    case 1147:
    case 1149:
    case 1151:
    case 1153:
    case 1169:
    case 1171:
    case 1173:
    case 1175:
    case 1177:
    case 1179:
    case 1181:
    case 1183:
    case 1185:
    case 1187:
    case 1189:
    case 1191:
    case 1193:
    case 1195:
    case 1197:
    case 1199:
    case 1201:
    case 1203:
    case 1205:
    case 1207:
    case 1209:
    case 1211:
    case 1213:
    case 1215:
    case 1218:
    case 1220:
    case 1224:
    case 1228:
    case 1233:
    case 1235:
    case 1237:
    case 1239:
    case 1241:
    case 1243:
    case 1245:
    case 1247:
    case 1249:
    case 1251:
    case 1253:
    case 1255:
    case 1257:
    case 1259:
    case 1263:
    case 1265:
    case 1267:
    case 1269:
    case 1273:
    case 7681:
    case 7683:
    case 7685:
    case 7687:
    case 7689:
    case 7691:
    case 7693:
    case 7695:
    case 7697:
    case 7699:
    case 7701:
    case 7703:
    case 7705:
    case 7707:
    case 7709:
    case 7711:
    case 7713:
    case 7715:
    case 7717:
    case 7719:
    case 7721:
    case 7723:
    case 7725:
    case 7727:
    case 7729:
    case 7731:
    case 7733:
    case 7735:
    case 7737:
    case 7739:
    case 7741:
    case 7743:
    case 7745:
    case 7747:
    case 7749:
    case 7751:
    case 7753:
    case 7755:
    case 7757:
    case 7759:
    case 7761:
    case 7763:
    case 7765:
    case 7767:
    case 7769:
    case 7771:
    case 7773:
    case 7775:
    case 7777:
    case 7779:
    case 7781:
    case 7783:
    case 7785:
    case 7787:
    case 7789:
    case 7791:
    case 7793:
    case 7795:
    case 7797:
    case 7799:
    case 7801:
    case 7803:
    case 7805:
    case 7807:
    case 7809:
    case 7811:
    case 7813:
    case 7815:
    case 7817:
    case 7819:
    case 7821:
    case 7823:
    case 7825:
    case 7827:
    case 7829:
    case 7841:
    case 7843:
    case 7845:
    case 7847:
    case 7849:
    case 7851:
    case 7853:
    case 7855:
    case 7857:
    case 7859:
    case 7861:
    case 7863:
    case 7865:
    case 7867:
    case 7869:
    case 7871:
    case 7873:
    case 7875:
    case 7877:
    case 7879:
    case 7881:
    case 7883:
    case 7885:
    case 7887:
    case 7889:
    case 7891:
    case 7893:
    case 7895:
    case 7897:
    case 7899:
    case 7901:
    case 7903:
    case 7905:
    case 7907:
    case 7909:
    case 7911:
    case 7913:
    case 7915:
    case 7917:
    case 7919:
    case 7921:
    case 7923:
    case 7925:
    case 7927:
    case 7929: return c + -1;
    case 305: return c + -232;
    case 383: return c + -300;
    case 454:
    case 457:
    case 460:
    case 499: return c + -2;
    case 477:
    case 1010: return c + -79;
    case 595: return c + -210;
    case 596: return c + -206;
    case 601: return c + -202;
    case 603: return c + -203;
    case 608: return c + -205;
    case 611: return c + -207;
    case 616: return c + -209;
    case 617:
    case 623: return c + -211;
    case 626: return c + -213;
    case 629: return c + -214;
    case 640:
    case 643:
    case 648: return c + -218;
    case 658: return c + -219;
    case 837: return c + 84;
    case 940: return c + -38;
    case 962: return c + -31;
    case 972: return c + -64;
    case 976: return c + -62;
    case 977: return c + -57;
    case 981: return c + -47;
    case 982: return c + -54;
    case 1008: return c + -86;
    case 1009: return c + -80;
    case 7835: return c + -59;
    case 8017:
    case 8019:
    case 8021:
    case 8023: return c + 8;
    case 8115:
    case 8131:
    case 8179: return c + 9;
    case 8126: return c + -7205;
    case 8165: return c + 7;
    default: return c;
    }
}
