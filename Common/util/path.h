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
// Platform-independent Path functions
//
//=============================================================================
#pragma once

#include "util/string.h"

#if AGS_PLATFORM_OS_WINDOWS
#define PATH_ALT_SEPARATOR    ('\\')
#define PATH_DEVICE_SEPARATOR (':')
#else
#define PATH_ALT_SEPARATOR    ('/')
#define PATH_DEVICE_SEPARATOR ('\0')
#endif

namespace AGS
{
namespace Common
{

namespace Path
{
// Returns "." (current dir) if the path does not contain a parent segment
String GetParent(const String &path);
String GetFilename(const String &path);
String GetFilenameNoExt(const String &path);
// Without the dot
String GetFileExtension(const String &path);
String RemoveExtension(const String &filename);
// ext is given without the dot
String ReplaceExtension(const String &filename, const String &ext);

// Compares the paths made absolute (MakeAbsolutePath) and without trailing slashes, case-sensitively where the
// filesystem is (AGS_CASE_SENSITIVE_FILESYSTEM), else case-insensitively as UTF-8.
// The result value corresponds to stdlib strcmp function.
int ComparePaths(const String &path1, const String &path2);

// Returns path to the actual directory, referenced by given path;
// if path is a directory, returns path unchanged, if path is a file, returns
// parent directory containing that file.
// FIXME: this function is misleading, and does a "directory exists" check,
// which is not always wanted (and may be not suitable for performance reasons);
// Path namespace must not rely on actual fs entries existance,
// check all this function uses and replace the solution, get rid of this func!
String GetDirectoryPath(const String &path);
// Tells if the path points to the parent path's location or lower directory;
// return FALSE if the path points to outside of the parent location.
// Both are made absolute first (as MakeAbsolutePath does, but an empty path is the current directory) and
// compared with case. A parent without a separator at the end is taken as a file in its folder; a name that
// ends in ".." below the parent counts as a step out of it.
bool IsSameOrSubDir(const String &parent, const String &path);
// An empty path and any path that starts with '.' (a hidden file's name too) count as relative.
bool IsRelativePath(const String &path);
bool IsOnlyFilename(const String &path);

// Makes a path have only '/' slashes; this is to make it easier to work
// with path, knowing it contains only one type of directory separators
void FixupPath(String &path);
// Fixups path and removes trailing slash, but not of "/" or (on Windows) of "x:/"
String MakePathNoSlash(const String &path);
// The form in which a project file stores a path (Game.agf's source files): a relative path with '/' for
// each '\\', on every system, so that a project written on Windows names the same file elsewhere. A path
// that is absolute on some system is returned as it is: one that starts with '/' or '\\' (a UNC path
// too), or with a letter and ':'.
String MakeStoredPath(const String &path);
// Converts any path to an absolute path; relative paths are assumed to
// refer to the current working directory (on Windows, of the drive they name).
// The result has '/' separators, no "." or ".." name but at the end, and on Windows
// a lower case drive letter; an empty path stays empty. Nothing in the path needs to exist.
String MakeAbsolutePath(const String &path);
String MakePath(const String &parent, const String &filename, const String &ext);
// Creates path by combining directory and executable file name,
// ensures a executable's extension depending on the current platform (i.e. ".exe" on Windows).
String MakeExePath(const String &parent_path, const String &exe_filename);
String &AppendPath(String &path, const String &child);
String ConcatPaths(const String &parent, const String &child);
// Concatenates paths into the buffer, returns the buffer;
// warning: passing buffer as one of the path params results in UB
String ConcatPaths(String &buf, const String &parent, const String &child);

// Substitutes illegal characters (control characters and \/:?"<>|*) with '_'. This function uses a
// combined set of illegal chars from all the supported platforms to make a name that
// could be copied across systems without problems.
String FixupSharedFilename(const String &filename);

#if AGS_PLATFORM_OS_ANDROID
// Strips a leading '/' or "./"
String GetPathInForeignAsset(const String &filename);
#endif

// NOTE: these are only required for internal util implementations
#if AGS_PLATFORM_OS_WINDOWS
// Converts system wide-char path into a UTF-8 string
String WidePathToUTF8(const wchar_t *wide_path);
#endif
} // namespace Path

} // namespace Common
} // namespace AGS
