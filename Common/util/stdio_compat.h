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
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <time.h>

typedef int64_t file_off_t;

// Size of a buffer enough for a UTF-8 path
#ifdef __cplusplus
const size_t MAX_PATH_SZ = 1024u;
#else
#define MAX_PATH_SZ (1024u)
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    // Paths are UTF-8 (on Windows they are converted to wide chars).
    // A function that returns int returns 0 for success, as the C library's do, except the three *_exists:
    // they return nonzero for true.
    FILE *ags_fopen(const char *path, const char *mode);
    int ags_fseek(FILE *stream, file_off_t offset, int whence);
    file_off_t ags_ftell(FILE *stream);

    int ags_file_exists(const char *path);
    int ags_directory_exists(const char *path);
    int ags_path_exists(const char *path);
    // These two return -1 if the file cannot be read
    file_off_t ags_file_size(const char *path);
    time_t ags_file_time(const char *path);

    int ags_file_remove(const char *path);
    // Without overwrite an existing dst is left alone and 0 is returned
    int ags_file_rename(const char *src, const char *dst, int overwrite);
    int ags_file_copy(const char *src, const char *dst, int overwrite);
    // An existing dst file is always removed first: overwrite is not read
    int ags_file_link(const char *src, const char *dst, int overwrite);
    int ags_file_truncate(const char *path, file_off_t length);

#ifdef __cplusplus
}
#endif
