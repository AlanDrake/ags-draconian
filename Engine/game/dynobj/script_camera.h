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

// ScriptCamera keeps a reference to actual room Camera in script.
struct ScriptCamera final : AGSCCDynamicObject
{
public:
    ScriptCamera(int id);

    // Negative means the camera was deleted
    int GetID() const { return _id; }
    void SetID(int id) { _id = id; }
    void Invalidate() { _id = -1; }

    const char *GetType() override;
    int Dispose(void *address, bool force) override;
    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;

protected:
    size_t CalcSerializeSize(const void *address) override;
    void Serialize(const void *address, AGS::Common::Stream *out) override;

private:
    int _id = -1; // index of the room camera in Game::Viewports
};

ScriptCamera *Camera_Unserialize(int handle, AGS::Common::Stream *in, size_t data_sz);
