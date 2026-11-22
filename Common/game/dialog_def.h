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
// A Dialog Topic (a set of conversation options).
//
//=============================================================================
#pragma once

#include "util/stream.h"
#include "util/string.h"
#include "util/string_types.h"

namespace AGS
{
namespace Common
{
class Stream;
template <typename T>
struct FieldTable;
} // namespace Common
} // namespace AGS

// Dialog Topic flags
#define DTFLG_SHOWPARSER 0x0001 // show parser in this topic

// Dialog Options flags
#define DFLG_ON            0x00000001 // currently enabled
#define DFLG_OFFPERM       0x00000002 // off forever (can't be trurned on)
#define DFLG_NOREPEAT      0x00000004 // character doesn't say it when clicked
#define DFLG_HASBEENCHOSEN 0x00000008 // dialog option is 'read'
#define DFLG_TEXTSET       0x00000010 // option's text modified at runtime

// Old-style dialog script commands and keywords
#define DCHAR_NARRATOR 999
#define DCHAR_PLAYER   998

#define LEGACY_MAXTOPICOPTIONS 30

struct DialogOptionDef
{
    // The option's text; in the engine's live copy, the script may change it (Dialog.SetOptionText, DFLG_TEXTSET)
    AGS::Common::String Text;
    int Flags = 0;       // DFLG_* flags
    int EntryPoint = -1; // old-style dialog script entry point

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<DialogOptionDef> Fields();
};

struct DialogDef
{
    AGS::Common::String ScriptName;
    int Flags = 0; // DialogDef flags (DTFLG_*)
    std::vector<DialogOptionDef> Options;
    int StartEntryPoint = -1; // old-style dialog script entry point
    size_t CodeSize = 0u;     // old-style dialog script size
    // Custom property values that the game file gives the dialog
    AGS::Common::StringIMap Properties;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<DialogDef> Fields();

    uint32_t GetOptionCount() const { return Options.size(); }

    void ReadFromFile_v321(AGS::Common::Stream *in);
    void ReadFromFile_v363(AGS::Common::Stream *in);
};
