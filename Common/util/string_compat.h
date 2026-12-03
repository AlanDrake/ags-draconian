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

#include "platform/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

    char *ags_strlwr(char *s);
    char *ags_strupr(char *s);
    int ags_stricmp(const char *, const char *);
    int ags_strnicmp(const char *, const char *, size_t);
    char *ags_strstr(const char *haystack, const char *needle);
    // Returns 0, EINVAL (a null or overlapping buffer) or ERANGE (src does not fit: dest holds the cut text);
    // a count of SIZE_MAX copies the whole src
    int ags_strncpy_s(char *dest, size_t dest_sz, const char *src, size_t count);

#ifdef __cplusplus
}
#endif
