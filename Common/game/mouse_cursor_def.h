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

#include "util/stream.h"
#include "util/string.h"

namespace AGS
{
namespace Common
{
template <typename T>
struct FieldTable;
} // namespace Common
} // namespace AGS

// Cursor flags
#define MCF_ANIMMOVE 0x01
#define MCF_DISABLED 0x02 // enabled for the cursor-cycling and display
#define MCF_STANDARD 0x04 // a part of the cursor-cycling
#define MCF_HOTSPOT  0x08 // only animate when over hotspot
#define MCF_EVENT    0x10 // generates interaction events

#define LEGACY_MAX_CURSOR_NAME_LENGTH 10

// Standard cursor roles.
// These are used in built-in engine's behavior.
enum CursorRole : int
{
    kCursorRole_None = -1,
    kCursorRole_Walk = 0,
    kCursorRole_Look = 1,
    kCursorRole_Interact = 2,
    kCursorRole_UseInv = 4,
    kCursorRole_Pointer = 6,
    kCursorRole_Wait = 7,
    kNumCursorRoles
};

struct MouseCursorDef
{
    uint8_t Flags = 0;
    CursorRole Role = kCursorRole_None;
    int Sprite = 0;
    short HotspotX = 0, HotspotY = 0;
    short View = -1;
    int AnimationDelay = 5;

    AGS::Common::String ScriptName; // script name

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<MouseCursorDef> Fields();

    void ReadFromFile(AGS::Common::Stream *in);
    void WriteToFile(AGS::Common::Stream *out) const;
};
