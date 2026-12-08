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
#include "util/path.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "platform/platform.h"
#if AGS_PLATFORM_OS_WINDOWS
#include "platform/windows/windows.h"

#include <direct.h>
#else
#include <pwd.h>

#include "util/directory.h"
#endif
#include "util/file.h"
#include "util/stdio_compat.h"

namespace AGS
{
namespace Common
{

namespace Path
{

String GetParent(const String &path)
{
    const char *cstr = path.GetCStr();
    const char *ptr_end = cstr + path.GetLength();
    for (const char *ptr = ptr_end; ptr >= cstr; --ptr)
    {
        if (*ptr == '/' || *ptr == PATH_ALT_SEPARATOR)
            return String(cstr, ptr - cstr);
    }
    return ".";
}

String GetFilename(const String &path)
{
    const char *cstr = path.GetCStr();
    const char *ptr_end = cstr + path.GetLength();
    for (const char *ptr = ptr_end; ptr >= cstr; --ptr)
    {
        if (*ptr == '/' || *ptr == PATH_ALT_SEPARATOR)
            return String(ptr + 1);
    }
    return path;
}

String GetFilenameNoExt(const String &path)
{
    const char *cstr = path.GetCStr();
    const char *ptr_end = cstr + path.GetLength();
    const char *cstr_end_at = nullptr;
    for (const char *ptr = ptr_end; ptr >= cstr; --ptr)
    {
        if (*ptr == '.' && !cstr_end_at)
            cstr_end_at = ptr;

        if (*ptr == '/' || *ptr == PATH_ALT_SEPARATOR)
            return String(ptr + 1, cstr_end_at ? (cstr_end_at - ptr - 1) : SIZE_MAX);
    }
    return path;
}

String GetFileExtension(const String &path)
{
    const char *cstr = path.GetCStr();
    const char *ptr_end = cstr + path.GetLength();
    for (const char *ptr = ptr_end; ptr >= cstr; --ptr)
    {
        if (*ptr == '.')
            return String(ptr + 1);
        if (*ptr == '/' || *ptr == PATH_ALT_SEPARATOR)
            break;
    }
    return "";
}

String RemoveExtension(const String &filename)
{
    const char *cstr = filename.GetCStr();
    const char *ptr_end = cstr + filename.GetLength();
    for (const char *ptr = ptr_end; ptr >= cstr; --ptr)
    {
        if (*ptr == '.')
            return String(cstr, ptr - cstr);
        if (*ptr == '/' || *ptr == PATH_ALT_SEPARATOR)
            break;
    }
    return filename;
}

String ReplaceExtension(const String &filename, const String &ext)
{
    String noext = RemoveExtension(filename);
    return String::FromFormat("%s.%s", noext.GetCStr(), ext.GetCStr());
}

int ComparePaths(const String &path1, const String &path2)
{
    // Make minimal absolute paths
    String fixed_path1 = MakeAbsolutePath(path1);
    String fixed_path2 = MakeAbsolutePath(path2);

    fixed_path1.TrimRight('/');
    fixed_path2.TrimRight('/');

    int cmp_result =
#if defined AGS_CASE_SENSITIVE_FILESYSTEM
        fixed_path1.Compare(fixed_path2);
#else
        fixed_path1.CompareUtf8NoCase(fixed_path2);
#endif // AGS_CASE_SENSITIVE_FILESYSTEM
    return cmp_result;
}

String GetDirectoryPath(const String &path)
{
    if (File::IsDirectory(path))
        return path;

    String dir = path;
    FixupPath(dir);
    size_t slash_at = dir.FindCharReverse('/');
    if (slash_at != String::NoIndex)
    {
        dir.ClipMid(slash_at + 1);
        return dir;
    }
    return "./";
}

namespace
{

// The absolute form of a path that MakeAbsolutePath returns and IsSameOrSubDir compares. A relative path is
// appended to the current directory (on Windows that of the drive it names); both separators become '/' and a
// run of them one; "/./" becomes "/", and "/../" takes the name before it with it, never the root or a drive;
// a "." or ".." at the end stays. A path that starts with '#' counts as absolute. On Windows the result starts
// with the drive letter in lower case and ':', the current drive's when the path names none ('`' when the
// current directory is a UNC path); elsewhere, but on Android and iOS, a leading "~" or "~user" is that home
// directory. Names keep their case.
String MakeCanonicalPath(const String &path)
{
    const char *name = path.GetCStr();
    String result;
    bool is_relative = true;
#if AGS_PLATFORM_OS_WINDOWS
    const auto lower_ascii = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    int drive = -1; // 0 is A
    const char letter = lower_ascii(name[0]);
    if (letter >= 'a' && letter <= 'z' && name[1] == ':')
    {
        drive = letter - 'a';
        name += 2;
    }
    else
    {
        drive = _getdrive() - 1;
    }
    result.AppendChar(static_cast<char>('a' + drive));
    result.AppendChar(':');
#elif !AGS_PLATFORM_OS_ANDROID && !AGS_PLATFORM_OS_IOS
    if (name[0] == '~')
    {
        const char *tail = name + 1;
        const char *home = nullptr;
        if (*tail == '/' || *tail == 0)
        {
            home = getenv("HOME");
        }
        else
        {
            const char *user_end = strchr(tail, '/');
            if (!user_end)
            {
                user_end = tail + strlen(tail);
            }
            const passwd *user = getpwnam(String(tail, static_cast<size_t>(user_end - tail)).GetCStr());
            if (user && user->pw_dir)
            {
                home = user->pw_dir;
                tail = user_end;
            }
        }
        // Without a home directory "~" is a name
        if (home)
        {
            result = home;
            name = tail;
            is_relative = false;
        }
    }
#endif

    if (is_relative && name[0] != '/' && name[0] != PATH_ALT_SEPARATOR && name[0] != '#')
    {
#if AGS_PLATFORM_OS_WINDOWS
        // _wgetdcwd's drive 0 is the current one, 1 is A
        String dir;
        wchar_t *wdir = _wgetdcwd(drive + 1, nullptr, MAX_PATH_SZ);
        if (wdir)
        {
            dir = WidePathToUTF8(wdir);
            free(wdir);
        }
#else
        String dir = Directory::GetCurrentDirectory();
#endif
        const char last = dir.GetLast();
        if (dir.IsEmpty() ||
            (last != '/' && last != PATH_ALT_SEPARATOR && last != PATH_DEVICE_SEPARATOR && last != '#'))
        {
            dir.AppendChar('/');
        }
#if AGS_PLATFORM_OS_WINDOWS
        // The drive is in the result already
        const char dir_letter = lower_ascii(dir.GetAt(0));
        if (dir_letter >= 'a' && dir_letter <= 'z' && dir.GetAt(1) == ':')
        {
            dir.ClipLeft(2);
        }
#endif
        result.Append(dir);
    }
    result.Append(name);

    result.Replace('\\', '/');
    result.MergeSequences('/');
    for (size_t at = result.FindString("/./"); at != String::NoIndex; at = result.FindString("/./", at))
    {
        result.ClipMid(at, 2);
    }
    for (size_t at = result.FindString("/../"); at != String::NoIndex; at = result.FindString("/../"))
    {
        // What stays ends at the separator before the name that "/../" takes, or at the character after a
        // drive's ':', or at the first character
        const char *cstr = result.GetCStr();
        size_t keep_last = 0;
        for (size_t i = at; i-- > 1;)
        {
            if (cstr[i] == '/')
            {
                keep_last = i;
                break;
            }
            if (cstr[i] == PATH_DEVICE_SEPARATOR)
            {
                keep_last = i + 1;
                break;
            }
        }
        size_t keep = keep_last + 1;
        while (keep < at && (static_cast<unsigned char>(cstr[keep]) & 0xC0) == 0x80)
        {
            ++keep; // the rest of a UTF-8 character
        }
        result.ClipMid(keep, at + 4 - keep);
    }
    return result;
}

} // namespace

bool IsSameOrSubDir(const String &parent, const String &path)
{
    // "." as it is would be a file named "." in the current directory
    const String abs_parent = MakeCanonicalPath(parent == "." ? "./" : parent);
    const String abs_path = MakeCanonicalPath(path == "." ? "./" : path);
    // Each one's folder ends at its last separator (on Windows also at a drive's ':'): a parent without a
    // separator at the end is a file in its folder
    const auto folder_length = [](const String &p)
    {
        size_t length = 0;
        for (size_t i = 0; i < p.GetLength(); ++i)
        {
            if (p[i] == '/' || p[i] == PATH_DEVICE_SEPARATOR)
            {
                length = i + 1;
            }
        }
        return length;
    };
    const size_t parent_folder = folder_length(abs_parent);
    const size_t path_folder = folder_length(abs_path);
    // The folders compared exactly (with case), up to their first difference
    size_t common = 0;
    size_t after_separator = 0; // after the last separator they have in common; 0 if none
    for (; common < parent_folder && common < path_folder && abs_parent[common] == abs_path[common]; ++common)
    {
        if (abs_parent[common] == '/')
        {
            after_separator = common + 1;
        }
    }
    if (after_separator == 0)
    {
        return false;
    }
    // A name of the parent's folder that the path does not share is a step out of it
    for (size_t i = after_separator; common < parent_folder && i < parent_folder; ++i)
    {
        if (abs_parent[i] == '/')
        {
            return false;
        }
    }
    // So is a name that ends in ".." on the way from there to the path
    for (const char *step = strstr(abs_path.GetCStr() + after_separator, ".."); step; step = strstr(step, ".."))
    {
        step += 2;
        if (*step == '/' || *step == 0)
        {
            return false;
        }
    }
    return true;
}

bool IsRelativePath(const String &path)
{
    // Consider empty path relative
    if (path.IsEmpty())
        return true;

    // All filenames that start with a '.' are relative.
    if (path[0] == '.')
        return true;

    // Filenames that contain a device separator (DOS/Windows)
    // or start with a '/' (Unix) are considered absolute.
#if AGS_PLATFORM_OS_WINDOWS
    if (path.FindChar(PATH_DEVICE_SEPARATOR) != String::NoIndex)
        return false;
#endif
    if ((path[0] == '/') || (path[0] == PATH_ALT_SEPARATOR))
        return false;
    return true;
}

bool IsOnlyFilename(const String &path)
{
    if (!IsRelativePath(path))
        return false;
#if AGS_PLATFORM_OS_WINDOWS
    return (path.FindChar('/') == String::NoIndex) && (path.FindChar(PATH_ALT_SEPARATOR) == String::NoIndex);
#else
    return (path.FindChar('/') == String::NoIndex);
#endif
}

void FixupPath(String &path)
{
#if AGS_PLATFORM_OS_WINDOWS
    path.Replace('\\', '/'); // bring Windows path separators to uniform style
#endif
    path.MergeSequences('/');
}

String MakeStoredPath(const String &path)
{
    const char *name = path.GetCStr();
    const bool has_drive = ((name[0] >= 'a' && name[0] <= 'z') || (name[0] >= 'A' && name[0] <= 'Z')) && name[1] == ':';
    if (name[0] == '/' || name[0] == '\\' || has_drive)
        return path;
    String stored = path;
    stored.Replace('\\', '/');
    return stored;
}

String MakePathNoSlash(const String &path)
{
    String dir_path = path;
    FixupPath(dir_path);
#if AGS_PLATFORM_OS_WINDOWS
    // if the path is 'x:/' don't strip the slash
    if (path.GetLength() == 3 && path[1u] == ':')
        ;
    else
#endif
        // if the path is '/' don't strip the slash
        if (dir_path.GetLength() > 1)
            dir_path.TrimRight('/');
    return dir_path;
}

String MakeAbsolutePath(const String &path)
{
    if (path.IsEmpty())
    {
        return "";
    }
    // "." as it is would keep a "/." at the end
    return MakeCanonicalPath(path == "." ? "./" : path);
}

String &AppendPath(String &path, const String &child)
{
    if (path.IsEmpty())
        path = child;
    else if (!child.IsEmpty())
        path.AppendFmt("/%s", child.GetCStr());
    FixupPath(path);
    return path;
}

String ConcatPaths(const String &parent, const String &child)
{
    if (parent.IsEmpty())
        return child;
    if (child.IsEmpty())
        return parent;
    String path = String::FromFormat("%s/%s", parent.GetCStr(), child.GetCStr());
    FixupPath(path);
    return path;
}

String ConcatPaths(String &buf, const String &parent, const String &child)
{
    if (parent.IsEmpty())
        buf = child;
    else if (child.IsEmpty())
        buf = parent;
    else
        buf.Format("%s/%s", parent.GetCStr(), child.GetCStr());
    FixupPath(buf);
    return buf;
}

String MakePath(const String &parent, const String &filename)
{
    String path = String::FromFormat("%s/%s", parent.GetCStr(), filename.GetCStr());
    FixupPath(path);
    return path;
}

String MakePath(const String &parent, const String &filename, const String &ext)
{
    String path = String::FromFormat("%s/%s.%s", parent.GetCStr(), filename.GetCStr(), ext.GetCStr());
    FixupPath(path);
    return path;
}

String MakeExePath(const String &parent_path, const String &exe_filename)
{
#if (AGS_PLATFORM_OS_WINDOWS)
    if (exe_filename.CompareRightNoCase(".exe") != 0)
        return Path::MakePath(parent_path, exe_filename, "exe");
#endif
    return Path::MakePath(parent_path, exe_filename);
}

String FixupSharedFilename(const String &filename)
{
    const char *illegal_chars = "\\/:?\"<>|*";
    String fixed_name = filename;
    for (size_t i = 0; i < filename.GetLength(); ++i)
    {
        if (filename[i] < ' ')
        {
            fixed_name.SetAt(i, '_');
        }
        else
        {
            for (const char *ch_ptr = illegal_chars; *ch_ptr; ++ch_ptr)
                if (filename[i] == *ch_ptr)
                    fixed_name.SetAt(i, '_');
        }
    }
    return fixed_name;
}

#if AGS_PLATFORM_OS_ANDROID
String GetPathInForeignAsset(const String &filename)
{
    if (filename.IsEmpty())
        return filename;

    if (filename[0] == '/')
    {
        return filename.Mid(1);
    }
    else if (filename[0] == '.' && filename[1] == '/')
    {
        return filename.Mid(2);
    }

    return filename;
}
#endif

#if AGS_PLATFORM_OS_WINDOWS
String WidePathToUTF8(const wchar_t *wide_path)
{
    char buf[MAX_PATH_SZ];
    int need_size = WideCharToMultiByte(CP_UTF8, 0, wide_path, -1, nullptr, 0, nullptr, nullptr);
    char *out_buf = (need_size <= MAX_PATH_SZ) ? buf : new char[need_size];
    WideCharToMultiByte(CP_UTF8, 0, wide_path, -1, out_buf, need_size, nullptr, nullptr);
    String utf8 = out_buf;
    if (out_buf != buf)
        delete[] out_buf;
    return utf8;
}
#endif

} // namespace Path

} // namespace Common
} // namespace AGS
