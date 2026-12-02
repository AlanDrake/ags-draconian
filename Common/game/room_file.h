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
// This unit provides functions for reading compiled room file (CRM)
// into the RoomDef structure, as well as extracting separate components,
// such as room scripts.
//
//=============================================================================
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "game/room_def.h"
#include "game/room_version.h"
#include "util/error.h"
#include "util/stream.h"
#include "util/string.h"

struct SpriteInfo;

namespace AGS
{
namespace Common
{

enum RoomFileErrorType
{
    kRoomFileErr_NoError,
    kRoomFileErr_FileOpenFailed,
    kRoomFileErr_SignatureFailed,
    kRoomFileErr_FormatNotSupported,
    kRoomFileErr_BlockListFailed,
    kRoomFileErr_UnknownBlockType,
    kRoomFileErr_OldBlockNotSupported,
    kRoomFileErr_IncompatibleEngine,
    kRoomFileErr_ScriptLoadFailed,
    kRoomFileErr_InconsistentData,
    kRoomFileErr_PropertiesBlockFormat,
    kRoomFileErr_InvalidPropertyValues,
    kRoomFileErr_BlockNotFound
};

enum RoomFileBlock
{
    kRoomFblk_None = 0,
    kRoomFblk_Main = 1,
    // Room script text source (was present in older room formats)
    kRoomFblk_Script = 2,
    // Old versions of compiled script (no longer supported)
    kRoomFblk_CompScript = 3,
    kRoomFblk_CompScript2 = 4,
    kRoomFblk_ObjectNames = 5,
    // Secondary room backgrounds
    kRoomFblk_AnimBg = 6,
    // The compiled script that rooms hold now
    kRoomFblk_CompScript3 = 7,
    kRoomFblk_Properties = 8,
    kRoomFblk_ObjectScNames = 9,
    // End of room data tag
    kRoomFile_EOF = 0xFF,
    kRoomFblk_FirstID = kRoomFblk_Main,
    kRoomFblk_LastID = kRoomFblk_ObjectScNames
};

String GetRoomFileErrorText(RoomFileErrorType err);
String GetRoomBlockName(RoomFileBlock id);

typedef TypedCodeError<RoomFileErrorType, GetRoomFileErrorText> RoomFileError;
typedef ErrorHandle<RoomFileError> HRoomFileError;
typedef std::unique_ptr<Stream> UStream;


// RoomDataSource defines a successfully opened room file
struct RoomDataSource
{
    static const String Signature;

    // Empty when the stream does not come from a file
    String Filename;
    RoomFileVersion DataVersion = kRoomVersion_Undefined;
    // The tool (and its version) that compiled the room
    String CompiledWith;
    UStream InputStream;

    RoomDataSource() = default;
    RoomDataSource(const String &filename, UStream &&stream, RoomFileVersion data_ver = kRoomVersion_Undefined)
        : Filename(filename),
          DataVersion(data_ver),
          InputStream(std::move(stream))
    {
    }
};

// Room data that running the room does not need
class RoomDataAux
{
public:
    String ScriptText;
};

// A room together with its auxiliary data
class RoomDataExt : public RoomDef, public RoomDataAux
{
};


// Opens room data for reading from the file; on success assigns a stream to RoomDataSource
HRoomFileError OpenRoomFile(const String &filename, RoomDataSource &src);
// Reads the header of the stream that src already holds
HRoomFileError OpenRoomFile(RoomDataSource &src);
HRoomFileError ReadRoomData(RoomDef *room, std::unique_ptr<Stream> &&in, RoomFileVersion data_ver);
// Reads room data and fills in auxiliary data, if one is found in the stream.
HRoomFileError ReadRoomData(RoomDataExt *room, std::unique_ptr<Stream> &&in, RoomFileVersion data_ver);
// Fixes up the loaded data and converts what older room versions stored differently
HRoomFileError UpdateRoomData(RoomDef *room, RoomFileVersion data_ver, const std::vector<SpriteInfo> *sprite_infos);
// Frees and resets room, then reads it and calls UpdateRoomData
HRoomFileError LoadRoom(RoomDef *room, std::unique_ptr<Stream> &&in, const std::vector<SpriteInfo> *sprite_infos);
// Only kRoomVersion_Current can be written; room_aux may be null
HRoomFileError WriteRoomData(const RoomDef *room, const RoomDataAux *room_aux, Stream *out, RoomFileVersion data_ver,
                             const String &compiled_with);
HRoomFileError WriteRoomData(const RoomDataExt *room, Stream *out, RoomFileVersion data_ver,
                             const String &compiled_with);

//
// Helper functions for the non-standard room file reading.
//

// Reading options for the tools that extract a part of a room
struct RoomReadOptions
{
    bool PartialRead = false;   // tells to ignore if a block is not fully read
    bool SkipImageData = false; // tells to skip room images (backgrounds, masks)
};

// Reads only the listed blocks and skips the rest; an extension block is listed as
// {kRoomFblk_None, "<extension id>"}
HRoomFileError ReadRoomData(RoomDef *room, RoomDataAux *room_aux, std::unique_ptr<Stream> &&in,
                            RoomFileVersion data_ver,
                            const std::vector<std::pair<RoomFileBlock, String>> &blocks_to_read,
                            const RoomReadOptions &read_opts);

// Extracts the script's source text from the room file, if it has one;
// the Editor's load_room_script (Editor/AGS.Native/agsnative.cpp) calls it
HRoomFileError ExtractScriptText(String &script, std::unique_ptr<Stream> &&in, RoomFileVersion data_ver);

} // namespace Common
} // namespace AGS
