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

#include <memory>

#include "game/game_version.h"
#include "util/error.h"
#include "util/version.h"


namespace AGS
{

namespace Common
{
class Bitmap;
class Stream;
} // namespace Common

namespace Engine
{

using Common::Bitmap;
using Common::ErrorHandle;
using Common::TypedCodeError;
using Common::Stream;
using Common::String;
using Common::Version;

typedef std::shared_ptr<Stream> PStream;

//-----------------------------------------------------------------------------
// Savegame version history
//
// 8      last old style saved game format (of AGS 3.2.1)
// 9      first new style (self-descriptive block-based) format version
// 10-13  revisions of 3.5.0 and 3.5.1
// Since 3.6.0: value is defined as AGS version represented as NN,NN,NN,NN.
// 3060300  3.6.3: the file format block (offsets, flags) and compressed components
// 4000000  the first 4.0 format; the 3.99.99 engines before it wrote 20 and 3999999
// 4000018  sync with 3.6.3 (the file format block and compression)
// This engine reads saves from 4000000 on (kSvgVersion_LowestSupported); an older one is refused with
// kSvgErr_FormatVersionNotSupported. A save is always written in the current version.
//-----------------------------------------------------------------------------
enum SavegameVersion
{
    kSvgVersion_Undefined = 0,
    kSvgVersion_400 = 4000000,
    kSvgVersion_400_18 = 4000018, // sync with 3.6.3 (added compression)
    kSvgVersion_Current = kSvgVersion_400_18,
    kSvgVersion_LowestSupported = kSvgVersion_400 // change if support dropped
};

// Error codes for save restoration routine
enum SavegameErrorType
{
    kSvgErr_NoError,
    kSvgErr_FileOpenFailed,
    kSvgErr_SignatureFailed,
    kSvgErr_FormatVersionNotSupported,
    kSvgErr_IncompatibleEngine,
    kSvgErr_GameGuidMismatch,
    kSvgErr_ComponentListOpeningTagFormat,
    kSvgErr_ComponentListClosingTagMissing,
    kSvgErr_ComponentOpeningTagFormat,
    kSvgErr_ComponentClosingTagFormat,
    kSvgErr_ComponentSizeMismatch,
    kSvgErr_UnsupportedComponent,
    kSvgErr_ComponentSerialization,
    kSvgErr_ComponentUnserialization,
    kSvgErr_InconsistentFormat,
    kSvgErr_UnsupportedComponentVersion,
    kSvgErr_GameContentAssertion,
    kSvgErr_InconsistentData,
    kSvgErr_InconsistentPlugin,
    kSvgErr_DifferentColorDepth,
    kSvgErr_GameObjectInitFailed,
    kSvgErr_ComponentUncompressedSizeMismatch,
    kSvgErr_InternalError,
    kNumSavegameError
};

// Returns the message for a savegame error code
String GetSavegameErrorText(SavegameErrorType err);

typedef TypedCodeError<SavegameErrorType, GetSavegameErrorText> SavegameError;
typedef ErrorHandle<SavegameError> HSaveError;

enum SaveFileFormatFlags
{
    // Compress save components (whenever applicable);
    // note that the save's description (header, environment info, user text) is never compressed;
    // the screenshot in it is always deflated, which its own flag (kSvgImage_Deflate) tells
    kSvgFmt_DeflateComponents = 0x0001
};

// The file format block, which follows the version number in the save header (since 4000018):
// five 32-bit values, FileFormatSize, Flags and the three offsets, in this order.
// FileFormatOffset is not stored in the file, it is the position where the block starts.
// All offsets count from the start of the file (the signature included).
struct SavegameFileFormat
{
    uint32_t FileFormatSize = 0u;   // size of the block, up to the environment info
    uint32_t Flags = 0u;            // SaveFileFormatFlags
    uint32_t FileFormatOffset = 0u; // offset of the file format block in the header
    uint32_t EnvInfoOffset = 0u;    // offset of the environment info block
    uint32_t UserDescOffset = 0u;   // offset of the user description block
    uint32_t GameDataOffset = 0u;   // offset of the game state data in file
};

// SavegameSource defines a successfully opened savegame stream
struct SavegameSource
{
    // Signature of the current savegame format
    static const String Signature;

    // Name of the savefile
    String Filename;
    // Savegame format version
    SavegameVersion Version;
    // A pointer to the opened stream
    std::unique_ptr<Stream> InputStream;

    // File format block of the save
    SavegameFileFormat Format;

    SavegameSource();
};

// Supported elements of savegame description;
// these may be used as flags to define valid fields
enum SavegameDescElem
{
    kSvgDesc_None = 0,
    kSvgDesc_EnvInfo = 0x0001,
    kSvgDesc_UserText = 0x0002,
    kSvgDesc_UserImage = 0x0004,
    kSvgDesc_FileFormat = 0x0008,
    kSvgDesc_All = 0xFFFF
};

// SavegameDescription describes savegame with information about the environment
// it was created in, and custom data provided by user
struct SavegameDescription
{
    // Savegame's slot number
    int Slot = -1;
    // Name of the engine that saved the game
    String EngineName;
    // Version of the engine that saved the game
    Version EngineVersion;
    // Guid of the game which made this save
    String GameGuid;
    // Legacy uniqueid of the game, for use in older games with no GUID
    int LegacyID = 0;
    // Title of the game which made this save
    String GameTitle;
    // Name of the main data file used; this is needed to properly
    // load saves made by "minigames"
    String MainDataFilename;
    // Game's main data version; should be checked early to know
    // if the save was made for the supported game format
    GameDataVersion MainDataVersion = kGameVersion_Undefined;
    // Native color depth of the game; this is required to
    // properly restore dynamic graphics from the save
    int ColorDepth = 0;

    // Save file format
    SavegameFileFormat Format;

    String UserText;
    std::unique_ptr<Bitmap> UserImage;

    SavegameDescription() = default;
    SavegameDescription(SavegameDescription &&desc) = default;
    SavegameDescription(const SavegameDescription &desc);
};

// SaveCmpSelection flags tell which save components to restore, and which to skip.
// WARNING: There are interconnected components, and some objects have resources saved
// as a part of another component, for example: Scripts data stores handles to managed
// objects, and managed objects are saved as a part of "Managed Pool".
// Overlays store references to Dynamic Sprites.
// If Scripts are not restored, then managed objects will become dangling (require true GC!),
// if Overlays are not restored, then dynamic sprites exclusively owned by them may become
// dangling as well.
//
// Therefore, for now, treat this list as partially a formality. Not all of these flags
// may be safely disabled when saving/restoring, these ones must be always present.
//
// For that reason, we allow only few of these flags to be controlled from the script.
// See kSaveCmp_ScriptIgnoreMask.
enum SaveCmpSelection
{
    kSaveCmp_None = 0,
    kSaveCmp_GameState = 0x00000001,
    kSaveCmp_Audio = 0x00000002,
    kSaveCmp_Characters = 0x00000004,
    kSaveCmp_Dialogs = 0x00000008,
    kSaveCmp_GUI = 0x00000010,
    kSaveCmp_InvItems = 0x00000020,
    kSaveCmp_Cursors = 0x00000040,
    kSaveCmp_Views = 0x00000080,
    kSaveCmp_DynamicSprites = 0x00000100,
    // [WARNING] not reliable to disable, requires a way to clean owned images
    kSaveCmp_Overlays = 0x00000200,
    // [WARNING] not reliable to disable, requires a way to clean managed objs and their resources (at the very least)
    kSaveCmp_Scripts = 0x00000400,
    // [WARNING] not reliable to disable, requires a way to clean managed objs and their resources (from room scripts)
    kSaveCmp_Rooms = 0x00000800,
    // [WARNING] not reliable to disable, requires a way to clean managed objs and their resources (from this room script)
    kSaveCmp_ThisRoom = 0x00001000,
    kSaveCmp_Plugins = 0x00002000,
    // Special component flags, setup strictly by the engine
    kSaveCmp_ObjectSprites = 0x80000000,
    kSaveCmp_All = 0xFFFFFFFF,

    // Components, allowed to be ignored by script's request
    kSaveCmp_ScriptIgnoreMask = kSaveCmp_Audio | kSaveCmp_Dialogs | kSaveCmp_GUI | kSaveCmp_Cursors | kSaveCmp_Views |
                                kSaveCmp_DynamicSprites | kSaveCmp_Plugins,
    // Components that a restore which does not take them from the save keeps as the running game has them (the
    // restored game is given them by the same component code). Of the others that a script may ignore, the dynamic
    // sprites are dropped (the script objects of those the save does not hold are reset to sprite 0) and the plugins
    // keep their own state.
    kSaveCmp_KeptWhenNotRestored = kSaveCmp_Audio | kSaveCmp_Dialogs | kSaveCmp_GUI | kSaveCmp_Cursors | kSaveCmp_Views
};

struct RestoreGameStateOptions
{
    // Which components to restore from the save
    SaveCmpSelection SelectedComponents = kSaveCmp_All;
    // Tells that the game data is in its initial state (the game has just started or was reset). Read by nothing: every
    // restore reads the save into a new game, which the restoration flags always say (kSaveRestore_ClearData)
    bool IsGameClear = false;

    RestoreGameStateOptions() = default;
    RestoreGameStateOptions(SaveCmpSelection select_cmp, bool game_clear)
        : SelectedComponents(select_cmp),
          IsGameClear(game_clear)
    {
    }
};

// SaveRestoreFeedback - provide an optional instruction to the engine
// after trying to restore a save.
struct SaveRestoreFeedback
{
    // Set when the game's "validate_restored_save" callback asked for a retry:
    // the caller restarts the game and restores the save again
    bool RetryWithClearGame = false;
    // The components that the retry must not restore (what the callback set in
    // RestoredSaveInfo.RetryWithoutComponents)
    SaveCmpSelection RetryWithoutComponents = kSaveCmp_None;
};


// Tests if this savegame file exists
// NOTE: this function is a pure formality now, made in case we'll have something
// like a virtual save files at some point (so you can't use File::IsFile).
bool DoesSavegameExist(const String &filename);
// Opens savegame for reading, and reads the save signature, version and the parts of the description
// selected by 'elems' into 'desc'; 'src' receives the open stream, positioned at the game data.
HSaveError OpenSavegame(const String &filename, SavegameSource &src, SavegameDescription &desc,
                        SavegameDescElem elems = kSvgDesc_All);
// Opens savegame, reads the savegame description (only the parts selected by 'elems'),
// and closes the file again
HSaveError OpenSavegame(const String &filename, SavegameDescription &desc, SavegameDescElem elems = kSvgDesc_All);
// Restores the game from the save stream, which must be positioned at the game data (see OpenSavegame): the save is
// read into a second game, started from the running game's definition aside (RUNTIME-SPLIT.md 8, "The restore, in
// order"); once it is read the running game is suspended (its room's fade-out and "after fade-out" events) and the
// games exchange their contents, the restored game is entered (its room loaded, validate_restored_save run). An error
// means that the game that was running goes on: one while reading leaves it untouched; a refusal by
// validate_restored_save, or a failure while entering, gives it back as it was, its screen fading in as after a restore.
// Fills in SaveRestoreFeedback from the read of the save, also when it fails.
HSaveError RestoreGameState(Stream *in, SavegameVersion save_ver, const SavegameDescription &desc,
                            const RestoreGameStateOptions &options, SaveRestoreFeedback &feedback);
// Prescans the game data from the save stream, collecting what the save contains without
// changing the game state; if the game script has "validate_restored_save", runs it on the result.
HSaveError PrescanSaveState(Stream *in, SavegameVersion save_ver, const SavegameDescription &desc,
                            const RestoreGameStateOptions &options);
// Creates the save file and writes the signature and the description (version, file format block,
// environment info, user text and image); fills in 'file_format' with the offsets known so far.
// Returns null if the file cannot be created. The game data goes next (SaveGameState).
std::unique_ptr<Stream> StartSavegame(const String &filename, const String &user_text, const Bitmap *user_image,
                                      SavegameFileFormat &file_format);
// Prepares game for saving state and writes the selected components into the save stream;
// 'compress' deflates the components that support it
void SaveGameState(Stream *out, SaveCmpSelection select_cmp, bool compress);

// Reads savegame's description out of the given file
HSaveError ReadSaveDescription(const String &filename, SavegameDescription &desc,
                               SavegameDescElem elems = kSvgDesc_All);
// Restores the game from the given file (RestoreGameState): an error means that the game that was running goes on;
// fills in SaveRestoreFeedback struct.
HSaveError RestoreSavegame(const String &filename, const RestoreGameStateOptions &options,
                           SaveRestoreFeedback &feedback);

// Writes a save file, using user description, and optionally restricting game data to selected components;
// 'compress_data' deflates the components that support it (sets kSvgFmt_DeflateComponents)
HSaveError SaveGame(const String &filename, const String &user_text, const Bitmap *user_image,
                    SaveCmpSelection select_cmp, bool compress_data = false);

} // namespace Engine
} // namespace AGS

class ScriptRestoredSaveInfo;

// Script API: RestoredSaveInfo::get_Cancel
bool SaveInfo_GetCancel(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::set_Cancel
void SaveInfo_SetCancel(ScriptRestoredSaveInfo *info, bool cancel);

// Script API: RestoredSaveInfo::get_RetryWithoutComponents
int SaveInfo_GetRetryWithoutComponents(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::set_RetryWithoutComponents
void SaveInfo_SetRetryWithoutComponents(ScriptRestoredSaveInfo *info, int cmp_selection);

// Script API: RestoredSaveInfo::get_HasExtraData
bool SaveInfo_HasExtraData(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_HasMissingData
bool SaveInfo_HasMissingData(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_IsPrescan
bool SaveInfo_IsPrescan(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_Slot
int SaveInfo_GetSlot(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_Description
const char *SaveInfo_GetDescription(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_EngineVersion
const char *SaveInfo_GetEngineVersion(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_GameVersion
const char *SaveInfo_GetGameVersion(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_AudioClipTypeCount
int SaveInfo_GetAudioClipTypeCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_CharacterCount
int SaveInfo_GetCharacterCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_DialogCount
int SaveInfo_GetDialogCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_GUICount
int SaveInfo_GetGUICount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::geti_GUIControlCount
int SaveInfo_GetGUIControlCount(ScriptRestoredSaveInfo *info, int index);

// Script API: RestoredSaveInfo::get_InventoryItemCount
int SaveInfo_GetInventoryItemCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_CursorCount
int SaveInfo_GetCursorCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_ViewCount
int SaveInfo_GetViewCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::geti_ViewLoopCount
int SaveInfo_GetViewLoopCount(ScriptRestoredSaveInfo *info, int index);

// Script API: RestoredSaveInfo::geti_ViewFrameCount
int SaveInfo_GetViewFrameCount(ScriptRestoredSaveInfo *info, int index);

// Script API: RestoredSaveInfo::get_GlobalScriptDataSize
int SaveInfo_GetGlobalScriptDataSize(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::get_ScriptModuleCount
int SaveInfo_GetScriptModuleCount(ScriptRestoredSaveInfo *info);

// Script API: RestoredSaveInfo::geti_ScriptModuleNames
const char *SaveInfo_GetScriptModuleNames(ScriptRestoredSaveInfo *info, int index);

// Script API: RestoredSaveInfo::geti_ScriptModuleDataSizes
int SaveInfo_GetScriptModuleDataSizes(ScriptRestoredSaveInfo *info, int index);

// Script API: RestoredSaveInfo::get_Room
int SaveInfo_GetRoom(ScriptRestoredSaveInfo *info);
