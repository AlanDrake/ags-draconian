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
// The library's header is C: this file compiles it as C and takes the address of every function it declares.
//
//=============================================================================
#include "ags_editor_native.h"

typedef void (*agsn_any_function)(void);

int agsn_c_header_function_count(void);

int agsn_c_header_function_count(void)
{
    const agsn_any_function functions[] = {
        (agsn_any_function)agsn_api_version,
        (agsn_any_function)agsn_ags_version,
        (agsn_any_function)agsn_last_error,
        (agsn_any_function)agsn_test_throw,
        (agsn_any_function)agsn_image_load,
        (agsn_any_function)agsn_image_create,
        (agsn_any_function)agsn_image_free,
        (agsn_any_function)agsn_image_get_info,
        (agsn_any_function)agsn_image_copy_pixels,
        (agsn_any_function)agsn_image_copy_palette,
        (agsn_any_function)agsn_image_copy_argb,
        (agsn_any_function)agsn_image_save,
        (agsn_any_function)agsn_spritefile_open,
        (agsn_any_function)agsn_spritefile_close,
        (agsn_any_function)agsn_spritefile_get_topmost,
        (agsn_any_function)agsn_spritefile_get_count,
        (agsn_any_function)agsn_spritefile_get_store_flags,
        (agsn_any_function)agsn_spritefile_get_compression,
        (agsn_any_function)agsn_spritefile_get_info,
        (agsn_any_function)agsn_spritefile_load,
        (agsn_any_function)agsn_spritewriter_create,
        (agsn_any_function)agsn_spritewriter_write_image,
        (agsn_any_function)agsn_spritewriter_write_empty,
        (agsn_any_function)agsn_spritewriter_copy_from,
        (agsn_any_function)agsn_spritewriter_finish,
        (agsn_any_function)agsn_spritewriter_free,
        (agsn_any_function)agsn_sprite_convert,
    };
    int count = 0;
    size_t i;
    for (i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i)
    {
        if (functions[i])
            ++count;
    }
    return count;
}
