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

#include "script/dynobj/cc_ags_dynamic_object.h"

// TODO: make a shared parent class for the script objects which serve
// as simple wrappers over an object index, and implement AGSCCDynamicObject.
// See classes like CCHotspot, CCWalkableArea, etc.
struct CCHotspot final : AGSCCDynamicObject
{
public:
    const char *GetType() override;
    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;

protected:
    size_t CalcSerializeSize(const void *address) override;
    void Serialize(const void *address, AGS::Common::Stream *out) override;
};
