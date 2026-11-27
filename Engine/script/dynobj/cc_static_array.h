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
// CCStaticArray is a formal manager for static arrays of values.
//
//=============================================================================
#pragma once

#include "script/dynobj/cc_ags_dynamic_object.h"


struct CCStaticArray : public AGSCCStaticObject
{
public:
    ~CCStaticArray() override = default;

    void Create(size_t elem_size, size_t elem_count = SIZE_MAX /*unknown*/)
    {
        _elemSize = elem_size;
        _elemCount = elem_count;
    }

private:
    size_t _elemSize = 0u;
    size_t _elemCount = 0u;
};
