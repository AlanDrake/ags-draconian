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
#include <cstdlib>
#include <vector>

#include "platform/platform.h"
#if AGS_PLATFORM_OS_WINDOWS
#include "platform/windows/windows.h"

#include <direct.h>
#else
#include <pwd.h>
#include <unistd.h>
#endif
#include "gtest/gtest.h"
#include "util/directory.h"
#include "util/path.h"
#include "util/stdio_compat.h"
#include "util/string_utils.h"

using namespace AGS::Common;

namespace
{

String Concat(const String &prefix, const char *rest)
{
    String str = prefix;
    str.Append(rest);
    return str;
}

#if AGS_PLATFORM_OS_WINDOWS
char LowerAscii(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}
#endif

// The current directory as MakeAbsolutePath begins a relative path with it: '/' separators, none at the
// end, on Windows a lower case drive letter
String CurrentDirPrefix()
{
    String dir = Directory::GetCurrentDirectory();
    dir.TrimRight('/');
#if AGS_PLATFORM_OS_WINDOWS
    if (dir.GetLength() > 1 && dir[1u] == ':')
    {
        dir.SetAt(0, LowerAscii(dir[0u]));
    }
#endif
    return dir;
}

// What MakeAbsolutePath puts before an absolute path without a drive: on Windows the current drive
String RootPrefix()
{
#if AGS_PLATFORM_OS_WINDOWS
    return CurrentDirPrefix().Left(2);
#else
    return "";
#endif
}

bool ChangeDir(const String &dir)
{
#if AGS_PLATFORM_OS_WINDOWS
    std::vector<wchar_t> wdir;
    StrUtil::ConvertUtf8ToWstr(dir.GetCStr(), wdir);
    return SetCurrentDirectoryW(wdir.data()) != 0;
#else
    return chdir(dir.GetCStr()) == 0;
#endif
}

} // namespace

TEST(Path, IsSameOrSubDir)
{
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/") == true);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/dir2/dir3/") == true);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/../") == true);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/dir2/../../") == true);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/../dir2/../dir3/") == true);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "..dir/") == true);

    ASSERT_TRUE(Path::IsSameOrSubDir(".", "../") == false);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "../") == false);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "/dir1/") == false);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/../../") == false);
    ASSERT_TRUE(Path::IsSameOrSubDir(".", "dir1/../dir2/../../dir3/") == false);
}

TEST(Path, IsSameOrSubDirOfRelativePaths)
{
    EXPECT_TRUE(Path::IsSameOrSubDir(".", "."));
    EXPECT_TRUE(Path::IsSameOrSubDir(".", ""));
    EXPECT_TRUE(Path::IsSameOrSubDir("", "x"));
    EXPECT_TRUE(Path::IsSameOrSubDir(".", "dir1\\dir2\\"));
    EXPECT_TRUE(Path::IsSameOrSubDir(".", "dir1//dir2/"));
    EXPECT_TRUE(Path::IsSameOrSubDir("../", "."));
    EXPECT_FALSE(Path::IsSameOrSubDir(".", ".."));
    // ".." without a separator at the end is a name in the current directory, so its folder is that directory
    EXPECT_TRUE(Path::IsSameOrSubDir("..", "."));
    // ".." at the end of the path is not resolved: the path counts as outside
    EXPECT_FALSE(Path::IsSameOrSubDir(".", "dir1/.."));
    EXPECT_TRUE(Path::IsSameOrSubDir(".", "no_such_dir/x"));
}

TEST(Path, IsSameOrSubDirOfAbsolutePaths)
{
    const String root = RootPrefix();
    const String parent = Concat(root, "/a/");
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b")));
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b/c/")));
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, parent));
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b/./c")));
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, Concat(root, "//a\\\\b")));
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b.../")));
    EXPECT_TRUE(Path::IsSameOrSubDir(parent, Concat(root, "/a/..b/")));
    EXPECT_TRUE(Path::IsSameOrSubDir(Concat(root, "/"), Concat(root, "/x")));
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/ab/")));
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/a/../b")));
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/")));
    // The folder itself without a separator at the end is a name in the folder above
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/a")));
    // A parent without a separator at the end is a file: its folder is the parent
    EXPECT_TRUE(Path::IsSameOrSubDir(Concat(root, "/a/b"), Concat(root, "/a/c")));
    // ".." at the end of the path is not resolved: the path counts as outside
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b/..")));
    // A name that ends in ".." counts as a step up
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b../")));
    EXPECT_FALSE(Path::IsSameOrSubDir(parent, Concat(root, "/a/b..")));
    // Non-ASCII names
    EXPECT_TRUE(Path::IsSameOrSubDir(Concat(root, "/\xC3\xA9/"), Concat(root, "/\xC3\xA9/\xC3\xBC")));
    EXPECT_FALSE(Path::IsSameOrSubDir(Concat(root, "/\xC3\xA9/"), Concat(root, "/\xC3\xA8/x")));
}

TEST(Path, MakeStoredPath)
{
    // The same answers on every system
    EXPECT_STREQ("Music/theme.ogg", Path::MakeStoredPath("Music\\theme.ogg").GetCStr());
    EXPECT_STREQ("Music/theme.ogg", Path::MakeStoredPath("Music/theme.ogg").GetCStr());
    EXPECT_STREQ("../shared/Art/hero.png", Path::MakeStoredPath("..\\shared/Art\\hero.png").GetCStr());
    EXPECT_STREQ("theme.ogg", Path::MakeStoredPath("theme.ogg").GetCStr());
    EXPECT_STREQ("", Path::MakeStoredPath("").GetCStr());
    // Absolute on some system: as it is
    EXPECT_STREQ("C:\\Fonts\\arial.ttf", Path::MakeStoredPath("C:\\Fonts\\arial.ttf").GetCStr());
    EXPECT_STREQ("c:Fonts\\arial.ttf", Path::MakeStoredPath("c:Fonts\\arial.ttf").GetCStr());
    EXPECT_STREQ("\\\\server\\share\\a.png", Path::MakeStoredPath("\\\\server\\share\\a.png").GetCStr());
    EXPECT_STREQ("\\Art\\a.png", Path::MakeStoredPath("\\Art\\a.png").GetCStr());
    EXPECT_STREQ("/home/ags/Art\\a.png", Path::MakeStoredPath("/home/ags/Art\\a.png").GetCStr());
}

TEST(Path, MakeAbsolutePathOfRelativePaths)
{
    const String cur = CurrentDirPrefix();
    EXPECT_STREQ(Path::MakeAbsolutePath("").GetCStr(), "");
    EXPECT_STREQ(Path::MakeAbsolutePath(".").GetCStr(), Concat(cur, "/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("./").GetCStr(), Concat(cur, "/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo").GetCStr(), Concat(cur, "/foo").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/").GetCStr(), Concat(cur, "/foo/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("./foo").GetCStr(), Concat(cur, "/foo").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("no_such_dir/x").GetCStr(), Concat(cur, "/no_such_dir/x").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/./bar").GetCStr(), Concat(cur, "/foo/bar").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/././bar/.").GetCStr(), Concat(cur, "/foo/bar/.").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/../bar").GetCStr(), Concat(cur, "/bar").GetCStr());
    // "." and ".." at the end stay
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/.").GetCStr(), Concat(cur, "/foo/.").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/..").GetCStr(), Concat(cur, "/foo/..").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/bar/../../..").GetCStr(), Concat(cur, "/..").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("..").GetCStr(), Concat(cur, "/..").GetCStr());
    const String up = Path::GetParent(cur);
    EXPECT_STREQ(Path::MakeAbsolutePath("../").GetCStr(), Concat(up, "/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("../foo").GetCStr(), Concat(up, "/foo").GetCStr());
    // Separators: both kinds become '/', a run of them one
    EXPECT_STREQ(Path::MakeAbsolutePath("foo//bar").GetCStr(), Concat(cur, "/foo/bar").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo\\bar").GetCStr(), Concat(cur, "/foo/bar").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo\\\\/bar\\").GetCStr(), Concat(cur, "/foo/bar/").GetCStr());
    // Names made of dots that are not "." or ".."
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/.../bar").GetCStr(), Concat(cur, "/foo/.../bar").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("foo/..bar/baz..").GetCStr(), Concat(cur, "/foo/..bar/baz..").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath(".foo/").GetCStr(), Concat(cur, "/.foo/").GetCStr());
    // Non-ASCII names
    EXPECT_STREQ(Path::MakeAbsolutePath("\xC3\xA9t\xC3\xA9/../\xC3\xBC").GetCStr(), Concat(cur, "/\xC3\xBC").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("\xE4\xB8\xAD/x").GetCStr(), Concat(cur, "/\xE4\xB8\xAD/x").GetCStr());
}

TEST(Path, MakeAbsolutePathOfAbsolutePaths)
{
    const String root = RootPrefix();
    EXPECT_STREQ(Path::MakeAbsolutePath("/").GetCStr(), Concat(root, "/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/a/./b/../c/").GetCStr(), Concat(root, "/a/c/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/a/b/../../../c/./d").GetCStr(), Concat(root, "/c/d").GetCStr());
    // "." and ".." at the end stay
    EXPECT_STREQ(Path::MakeAbsolutePath("/a/b/.").GetCStr(), Concat(root, "/a/b/.").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/a/b/..").GetCStr(), Concat(root, "/a/b/..").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/..").GetCStr(), Concat(root, "/..").GetCStr());
    // ".." beyond the root stays at the root
    EXPECT_STREQ(Path::MakeAbsolutePath("/../").GetCStr(), Concat(root, "/").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/../../a").GetCStr(), Concat(root, "/a").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/a/../../x").GetCStr(), Concat(root, "/x").GetCStr());
    // Separators: both kinds become '/', a run of them one (a leading pair included)
    EXPECT_STREQ(Path::MakeAbsolutePath("//a\\\\b//c").GetCStr(), Concat(root, "/a/b/c").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/a/b/").GetCStr(), Concat(root, "/a/b/").GetCStr());
    // Non-ASCII names
    EXPECT_STREQ(Path::MakeAbsolutePath("/\xC3\xA9/./\xC3\xBC/..").GetCStr(),
                 Concat(root, "/\xC3\xA9/\xC3\xBC/..").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("/\xC3\xA9/../\xC3\xBC").GetCStr(), Concat(root, "/\xC3\xBC").GetCStr());
    // A name that starts with '#' is taken as absolute
    EXPECT_STREQ(Path::MakeAbsolutePath("#foo/./x").GetCStr(), Concat(root, "#foo/x").GetCStr());
}

// The current directory has a name that is not ASCII
TEST(Path, MakeAbsolutePathInNonAsciiDirectory)
{
    const char *dir_name = "path_test_\xC3\xA9\xE4\xB8\xAD";
    const String old_dir = Directory::GetCurrentDirectory();
    Directory::DeleteDirectoryTree(dir_name);
    ASSERT_TRUE(Directory::CreateDirectory(dir_name));
    ASSERT_TRUE(ChangeDir(dir_name));

    const String cur = CurrentDirPrefix();
    const String abs_path = Path::MakeAbsolutePath("x");
    const bool is_sub_dir = Path::IsSameOrSubDir(".", "sub/");
    const bool is_outside = Path::IsSameOrSubDir(Concat(cur, "/"), "../x");

    ASSERT_TRUE(ChangeDir(old_dir));
    EXPECT_TRUE(Directory::DeleteDirectoryTree(dir_name));
    EXPECT_STREQ(abs_path.GetCStr(), Concat(cur, "/x").GetCStr());
    EXPECT_TRUE(abs_path.EndsWith("/path_test_\xC3\xA9\xE4\xB8\xAD/x")) << abs_path.GetCStr();
    EXPECT_TRUE(is_sub_dir);
    EXPECT_FALSE(is_outside);
}

#if AGS_PLATFORM_OS_WINDOWS

TEST(Path, MakeAbsolutePathWithDrive)
{
    EXPECT_STREQ(Path::MakeAbsolutePath("C:/Foo/Bar").GetCStr(), "c:/Foo/Bar");
    EXPECT_STREQ(Path::MakeAbsolutePath("c:\\Foo\\..\\Bar\\").GetCStr(), "c:/Bar/");
    EXPECT_STREQ(Path::MakeAbsolutePath("C:/../x").GetCStr(), "c:/x");
    EXPECT_STREQ(Path::MakeAbsolutePath("C:\\").GetCStr(), "c:/");

    // A drive without a separator after it: relative to the current directory of that drive
    const String cur = CurrentDirPrefix();
    const char drive = cur[0u];
    const char upper_drive = static_cast<char>(drive - 'a' + 'A');
    EXPECT_STREQ(Path::MakeAbsolutePath(String::FromFormat("%c:foo", drive)).GetCStr(), Concat(cur, "/foo").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath(String::FromFormat("%c:foo", upper_drive)).GetCStr(),
                 Concat(cur, "/foo").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath(String::FromFormat("%c:", upper_drive)).GetCStr(), Concat(cur, "/").GetCStr());

    // Another fixed drive, if there is one
    const DWORD drives = GetLogicalDrives();
    for (int other = 0; other < 26; ++other)
    {
        const wchar_t root[] = {static_cast<wchar_t>(L'A' + other), L':', L'\\', L'\0'};
        if (other == drive - 'a' || !(drives & (1u << other)) || GetDriveTypeW(root) != DRIVE_FIXED)
        {
            continue;
        }
        wchar_t *wcwd = _wgetdcwd(other + 1, nullptr, MAX_PATH_SZ);
        ASSERT_TRUE(wcwd != nullptr);
        String other_cur = Path::WidePathToUTF8(wcwd);
        free(wcwd);
        Path::FixupPath(other_cur);
        other_cur.TrimRight('/');
        other_cur.SetAt(0, LowerAscii(other_cur[0u]));
        EXPECT_STREQ(Path::MakeAbsolutePath(String::FromFormat("%c:foo/../bar", 'A' + other)).GetCStr(),
                     Concat(other_cur, "/bar").GetCStr());
        break;
    }
}

// A UNC name is taken as a path on the current drive
TEST(Path, MakeAbsolutePathOfUncPath)
{
    const String root = RootPrefix();
    EXPECT_STREQ(Path::MakeAbsolutePath("\\\\server\\share\\dir").GetCStr(),
                 Concat(root, "/server/share/dir").GetCStr());
    EXPECT_STREQ(Path::MakeAbsolutePath("//server/share/").GetCStr(), Concat(root, "/server/share/").GetCStr());
}

TEST(Path, IsSameOrSubDirWithDrives)
{
    // The drive letter in any case
    EXPECT_TRUE(Path::IsSameOrSubDir("C:/a/", "c:/a/b"));
    EXPECT_TRUE(Path::IsSameOrSubDir("c:\\a\\", "C:/a/b"));
    // A directory name is compared with its case
    EXPECT_FALSE(Path::IsSameOrSubDir("c:/A/", "c:/a/b"));
    EXPECT_FALSE(Path::IsSameOrSubDir("c:/a/", "d:/a/b"));
    // A UNC name is a path on the current drive
    EXPECT_TRUE(Path::IsSameOrSubDir("//server/share/", "\\\\server\\share\\x"));
    EXPECT_TRUE(Path::IsSameOrSubDir("//server/share/", Concat(RootPrefix(), "/server/share/x")));
}

#else // !AGS_PLATFORM_OS_WINDOWS

// Read from the code, not run on Windows
TEST(Path, AStoredPathWithBackslashesNamesTheFileOnPosix)
{
    // What a project written on Windows may hold: read as it is, the whole text is one file name here
    EXPECT_TRUE(Path::IsOnlyFilename("Music\\theme.ogg"));
    EXPECT_FALSE(Path::IsOnlyFilename(Path::MakeStoredPath("Music\\theme.ogg")));
}

// Read from the code, not run on Windows
TEST(Path, MakeAbsolutePathOfBackslashesOnPosix)
{
    // A backslash is a separator, but does not make a path absolute
    const String cur = CurrentDirPrefix();
    EXPECT_STREQ(Path::MakeAbsolutePath("\\a\\b").GetCStr(), Concat(cur, "/a/b").GetCStr());
    EXPECT_TRUE(Path::IsSameOrSubDir("/a/", "/a\\b"));
}

// Read from the code, not run on Windows
TEST(Path, MakeAbsolutePathOfHomeOnPosix)
{
    const String cur = CurrentDirPrefix();
    const char *old_home_env = getenv("HOME");
    const String old_home = old_home_env ? old_home_env : "";

    setenv("HOME", "/home/ags_test/", 1);
#if AGS_PLATFORM_OS_ANDROID || AGS_PLATFORM_OS_IOS
    // No home directory expansion on these
    EXPECT_STREQ(Path::MakeAbsolutePath("~/x").GetCStr(), Concat(cur, "/~/x").GetCStr());
#else
    EXPECT_STREQ(Path::MakeAbsolutePath("~").GetCStr(), "/home/ags_test/");
    EXPECT_STREQ(Path::MakeAbsolutePath("~/x/../y").GetCStr(), "/home/ags_test/y");
    EXPECT_TRUE(Path::IsSameOrSubDir("/home/ags_test/", "~/x"));
    // A user name after '~'
    EXPECT_STREQ(Path::MakeAbsolutePath("~ags_no_such_user/x").GetCStr(),
                 Concat(cur, "/~ags_no_such_user/x").GetCStr());
    const passwd *root_user = getpwnam("root");
    if (root_user)
    {
        String expect = root_user->pw_dir;
        expect.Append("/x");
        expect.MergeSequences('/');
        EXPECT_STREQ(Path::MakeAbsolutePath("~root/x").GetCStr(), expect.GetCStr());
    }
    // Only at the start
    EXPECT_STREQ(Path::MakeAbsolutePath("a/~/b").GetCStr(), Concat(cur, "/a/~/b").GetCStr());
    // Without HOME, "~" is a name
    unsetenv("HOME");
    EXPECT_STREQ(Path::MakeAbsolutePath("~/x").GetCStr(), Concat(cur, "/~/x").GetCStr());
#endif

    if (old_home_env)
    {
        setenv("HOME", old_home.GetCStr(), 1);
    }
    else
    {
        unsetenv("HOME");
    }
}

#endif // !AGS_PLATFORM_OS_WINDOWS
