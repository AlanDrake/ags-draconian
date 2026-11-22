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

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include "game/audio_clip_def.h"
#include "game/common_defines.h"
#include "game/dynobj/cc_serializer.h"
#include "game/game_def.h"
#include "game/room_limits.h"
#include "game/save/savegame.h"
#include "gfx/bitmap.h"
#include "media/audio/audiodefines.h"
#include "util/string.h"
#include "util/string_types.h"

class Game;
struct RoomState;

namespace AGS
{
namespace Common
{
class RoomDef;
template <typename T>
struct FieldTable;
} // namespace Common

namespace Engine
{

using AGS::Common::Bitmap;

typedef std::shared_ptr<Bitmap> PBitmap;

// PreservedParams keeps old values of particular gameplay
// parameters that are saved before the save restoration
// and either applied or compared to new values after
// loading save data
struct PreservedParams
{
    SavegameDescription Desc;

    // Script global data sizes
    size_t GlScDataSize = 0u;
    std::vector<String> ScriptModuleNames;
    std::vector<size_t> ScMdDataSize;

    PreservedParams() = default;
    PreservedParams(const SavegameDescription &desc) : Desc(desc) {}
};

// Flags for the image saved in header (usually a game screenshot)
enum SaveImageFlags
{
    kSvgImage_Present = 0x0001,
    kSvgImage_Deflate = 0x0002, // apply compression
};

// Audio playback state flags, used only in serialization
enum AudioSvgPlaybackFlags
{
    kSvgAudioPaused = 0x01
};

enum GameViewCamFlags
{
    kSvgGameAutoRoomView = 0x01
};

enum CameraSaveFlags
{
    kSvgCamPosLocked = 0x01
};

enum ViewportSaveFlags
{
    kSvgViewportVisible = 0x01
};

// SaveRestorationFlags mark the specifics of a restored save
enum SaveRestorationFlags
{
    kSaveRestore_Default = 0,
    // Allow save entries mismatching game contents:
    // - more entries, less entries, etc
    kSaveRestore_AllowMismatchExtra = 0x0002,
    kSaveRestore_AllowMismatchLess = 0x0004,
    // We detected that the save file has less data of certain type
    // than the game requires.
    kSaveRestore_MissingDataInSave = 0x0008,
    // We detected that the save file has more data of certain type
    // than the game requires.
    kSaveRestore_ExtraDataInSave = 0x0010,
    // Run a save scan only, gather data counts and assert matches
    kSaveRestore_Prescan = 0x0020,
    // Mask for finding out if save has any mismatches
    kSaveRestore_MismatchMask = kSaveRestore_MissingDataInSave | kSaveRestore_ExtraDataInSave,
    // Mask for the restoration result flags
    kSaveRestore_ResultMask = kSaveRestore_MissingDataInSave | kSaveRestore_ExtraDataInSave | kSaveRestore_Prescan
};

// SaveRestoreResult records allowances for the save restoration
// and the general result of the restoration process
struct SaveRestoreResult
{
    SaveRestorationFlags RestoreFlags = kSaveRestore_Default;
    // Recorded first data mismatch error, this will be reported if
    // save validation fails after restoring full save
    // NOTE: may expand this to a vector if desired to record ALL mismatches.
    String FirstMismatchError;
};

// SaveRestoredDataCounts contains numbers of different types of data
// found in the save file. This information may be passed to the game script,
// letting it detect whether save is applicable to the current game version.
struct SaveRestoredDataCounts
{
    uint32_t Dummy = 0u; // a dummy integer, used to record something that we are not interested in
    uint32_t AudioClipTypes = 0u;
    uint32_t Characters = 0u;
    uint32_t Dialogs = 0u;
    std::vector<uint32_t> DialogOptions;
    uint32_t GUIs = 0u;
    std::vector<uint32_t> GUIControls;
    uint32_t InventoryItems = 0u;
    uint32_t Cursors = 0u;
    uint32_t Views = 0u;
    std::vector<uint32_t> ViewLoops;
    std::vector<uint32_t> ViewFrames;
    uint32_t GlobalScriptDataSz = 0u;
    uint32_t ScriptModules = 0u;
    std::vector<String> ScriptModuleNames;
    std::vector<uint32_t> ScriptModuleDataSz;
    int Room = -1;                   // the room this save was made in
    AGS::Common::StringMap GameInfo; // game info from the game that made this save
};

// RestoredData keeps certain temporary data to help with
// the restoration process
struct RestoredData
{
    SaveRestoreResult Result;
    SaveRestoredDataCounts DataCounts;

    int FPS;
    // Unserialized bitmaps for dynamic surfaces
    std::vector<std::unique_ptr<Bitmap>> DynamicSurfaces;
    // Scripts global data
    struct ScriptData
    {
        std::vector<uint8_t> Data;
    };
    ScriptData GlobalScript;
    std::unordered_map<String, ScriptData> ScriptModules;
    // Generated RTTI is meant for remapping typeids
    // (in case they were changed in game), and provides placeholders
    // for types that were declared in unloaded (room) scripts
    RTTI GenRTTI;
    // Managed objects unserializer
    AGSDeSerializer ManObjReader;
    // Room data (has to be be preserved until room is loaded); -1 is no room (a restart point saved before the first
    // room, or a save without the "Loaded Room State" block)
    int Room = -1;
    std::vector<std::unique_ptr<Bitmap>> RoomBkgScene;
    std::unique_ptr<Bitmap> RoomMask[kNumRoomAreaTypes];
    short RoomLightLevels[MAX_ROOM_REGIONS];
    int RoomTintLevels[MAX_ROOM_REGIONS];
    short RoomZoomLevels1[MAX_WALK_AREAS];
    short RoomZoomLevels2[MAX_WALK_AREAS];
    // Mouse cursor parameters
    int CursorID;
    int CursorMode;
    // General audio: a playing channel, as the "Audio" block stores it (a record; its table is in savegame_blocks.cpp)
    struct ChannelInfo
    {
        int ClipID = -1;
        String FileName;
        uint8_t BundlingType = kAudioBundle_Undefined;
        int AudioType = AUDIOTYPE_UNDEFINED;
        int Flags = 0; // AudioSvgPlaybackFlags
        int Pos = 0;
        int Priority = 0;
        int Repeat = 0;
        int Vol = 0;
        int VolAsPercent = 0;
        int Pan = 0;
        int Speed = 0;
        int XSource = -1;
        int YSource = -1;
        int MaxDist = 0;

        static AGS::Common::FieldTable<ChannelInfo> Fields();
    };
    ChannelInfo AudioChans[TOTAL_AUDIO_CHANNELS];
    // Viewport and camera data, has to be preserved and applied only after
    // room gets loaded, because we must clamp these to room parameters.
    // Records of the "Game State" block, as the cameras and viewports below; their ID is their position in the list.
    struct ViewportData
    {
        int ID = -1;
        int Flags = 0; // ViewportSaveFlags
        int Left = 0;
        int Top = 0;
        int Width = 0;
        int Height = 0;
        int ZOrder = 0;
        int CamID = -1;
        int ShaderID = 0;
        int ShaderHandle = 0;

        static AGS::Common::FieldTable<ViewportData> Fields();
    };
    struct CameraData
    {
        int ID = -1;
        int Flags = 0; // CameraSaveFlags
        int Left = 0;
        int Top = 0;
        int Width = 0;
        int Height = 0;
        int ShaderID = 0;
        int ShaderHandle = 0;
        float Rotation = 0.f;
        Pointf Pivot;
        Point PivotOffset;

        static AGS::Common::FieldTable<CameraData> Fields();
    };
    std::vector<ViewportData> Viewports;
    std::vector<CameraData> Cameras;
    // The game's loop counter (main/game_run.cpp), which the "Game State" component holds: given to the engine when the
    // restored game is entered, not while the save is read into a game aside
    bool HasLoopCounter = false;
    uint32_t LoopCounter = 0u;
    // The plugins' data, as the "Plugin Data" component holds it (WritePluginSaveData), and the component's version: kept
    // by the reader and given to the plugins when the restored game is entered (ReadPluginSaveData), not while the save
    // is read into a game aside
    bool HasPluginData = false;
    int32_t PluginDataVersion = 0;
    std::vector<uint8_t> PluginData;
    // Whether the save held the game's options, all of them (the "Game State" block of the revisions; a legacy save
    // holds the first 40 and OPT_LIPSYNCTEXT): KeepAcrossRestore copies the running game's options that it lacks
    bool HasOptions = false;
    // Whether the save held the script names of the room states' entities (a names record of the "Room States" or the
    // "Loaded Room State" block, since kSaveRev_RoomRecords): CheckRestoredRoomNames compares them with the room files'
    bool HasRoomNames = false;

    RestoredData();
};

// The records of the blocks of savegame_blocks.cpp for what has no table of its own; their tables are in that file. The
// writer fills each from the game and its classes, the reader applies it as the legacy reader applies the same values.

// The "Game Info" block: the game's info map (GameDef::GameInfo), which a restore reads into
// RestoredData::DataCounts.GameInfo for "validate_restored_save" and does not give the game
struct SavedGameInfo
{
    AGS::Common::StringMap GameInfo;

    static AGS::Common::FieldTable<SavedGameInfo> Fields();
};

// The "Game State" block: the values of a Game outside its GameState (game_context.h) that a save holds
struct SavedGameValues
{
    int Options[GameDef::MAX_OPTIONS] =
        {}; // all; a restore takes those a script may set (GameDef::GetRestrictedOptions)
    int PlayerCharacterID = -1;
    int DialogBulletSprite = 0;
    int InventoryCursorHotspotSprite = 0;
    int InventoryCursorHotspotColor = 0;
    int InventoryCursorHotspotCrossColor = 0;
    int DefaultLipSyncFrame = 0;
    std::vector<uint8_t> Palette; // the 256 entries of Game::Palette as their bytes
    int FramesPerSecond = 0;      // a restore gives it to set_game_speed (RestoredData::FPS)
    uint32_t LoopCounter = 0u;    // the engine's (main/game_run.cpp; RestoredData::LoopCounter)
    int IfacePopped = -1;
    int Paused = 0;
    int CursorMode = 0; // Game::Cursor, which a restore sets from RestoredData::CursorMode and CursorID
    int CursorLook = 0;
    int MouseOnIface = -1;
    bool IsAutoRoomViewport = true; // GameViewports

    static AGS::Common::FieldTable<SavedGameValues> Fields();
};

// The "Game State" block: the current room's play values (Room, game/world/room_context.h). The load of the restored
// room sets some of them again.
struct SavedRoomValues
{
    int ScriptFinished = 0;
    int LoadedWidth = 0;
    int LoadedHeight = 0;
    int AnimBackgroundDelay = 0;
    int BgFrame = 0;
    int BgFrameLocked = 0;
    char WalkableAreasOn[MAX_WALK_AREAS] = {};
    int EnteredAtX = 0;
    int EnteredAtY = 0;
    int EnteredEdge = 0;

    static AGS::Common::FieldTable<SavedRoomValues> Fields();
};

// The "Audio" block: the channel counts of the saving engine and game, which the reader checks against this engine's
// (TOTAL_AUDIO_CHANNELS, MAX_GAME_CHANNELS)
struct SavedAudioChannelCounts
{
    int TotalChannels = 0;
    int GameChannels = 0;

    static AGS::Common::FieldTable<SavedAudioChannelCounts> Fields();
};

// The "Room States" block, and the temporary room's state in "Loaded Room State": the script names of a room state's
// entities, which their definition parts hold (RoomObjectBase::ScriptName, a row of role FromDefinition): one per
// object of the state, one per hotspot, region, walkable area and walk-behind. A restore gives them to the state's
// entities and checks them against the room file's (CheckRestoredRoomNames).
struct SavedRoomNames
{
    std::vector<String> Objects;
    std::vector<String> Hotspots;
    std::vector<String> Regions;
    std::vector<String> WalkAreas;
    std::vector<String> WalkBehinds;

    static AGS::Common::FieldTable<SavedRoomNames> Fields();
};

// The "Loaded Room State" block: what a script changed of the loaded room's regions and walkable areas, which lasts
// while the room is loaded and which the room file gives again at the next visit (the rows of role FromDefinition of
// RoomRegionDef and RoomWalkableAreaDef): the regions' Light and Tint, the walkable areas' ScalingFar and ScalingNear.
// A restore gives them to the room once it is loaded (RestoredData's RoomLightLevels..., ApplyRestoredRoomChanges).
struct SavedLoadedRoomAreas
{
    int RegionLights[MAX_ROOM_REGIONS] = {};
    int RegionTints[MAX_ROOM_REGIONS] = {};
    int WalkAreaScalingFar[MAX_WALK_AREAS] = {};
    int WalkAreaScalingNear[MAX_WALK_AREAS] = {};

    static AGS::Common::FieldTable<SavedLoadedRoomAreas> Fields();
};

// The script names of a room state's entities, and of a room's definition: the objects of its list, every hotspot,
// region, walkable area and walk-behind
SavedRoomNames RoomNamesOf(const RoomState &state);
SavedRoomNames RoomNamesOf(const AGS::Common::RoomDef &def);
// Gives a room state's entities these script names, in each list for the indices that the state and the names both have
void GiveRoomNames(const SavedRoomNames &names, RoomState &state);
// The error of a list whose object at index has another script name in the save than in the game, whatever the
// restore's flags (kSvgErr_GameContentAssertion): "Mismatching <list>: #<index> is "<saved>" in the save and "<in_game>"
// in the game."
HSaveError ScriptNameMismatch(const String &list, size_t index, const String &saved, const String &in_game);


enum PluginSvgVersion
{
    kPluginSvgVersion_Initial = 0,
    kPluginSvgVersion_36115 = 1,
};

// The layouts of the blocks of bytes (savegame_blocks.cpp; the same numbers as the legacy components of their names)
enum ScriptModulesSvgVersion
{
    kScriptModulesSvgVersion_Initial = 0,
    kScriptModulesSvgVersion_36200 = 3060200, // module names
};

enum RTTISaveVersion
{
    kRTTISvgVer_Initial = 4000000,
    kRTTISvgVer_400_22 = 4000022,
};

// FIXME: ReadManagedPool does not pass the component version to ccUnserializeAllObjects
enum ManagedPoolSavegameVersion
{
    kManagedPoolSvgVersion_400 = 4000000 // typeinfo for dynamic objects
};

Bitmap *ReadBitmap(Stream *in, bool compressed = false);
void SkipBitmap(Stream *in, bool compressed = false);
void WriteBitmap(const Bitmap *bmp, Stream *out, bool compressed = false);
// Runs plugin events, requesting to read save data from the given stream.
// NOTE: there's no error check in this function, because plugin API currently
// does not let plugins report any errors when restoring their saved data.
HSaveError ReadPluginSaveData(Stream *in, PluginSvgVersion svg_ver, soff_t max_size);
// Runs plugin events, requesting to write save data into the given stream.
HSaveError WritePluginSaveData(Stream *out);

// What the two formats of the game data share, the blocks (savegame_blocks.cpp, which defines these) and the legacy
// components (savegame_components.cpp): the tags around a list and its entries, the deflated data, the checks of the
// saved content against the game.
//
// Writes an opening ("<tag>") or a closing ("</tag>") tag
void WriteFormatTag(Stream *out, const String &tag, bool open = true);
// Reads an opening or a closing tag; false if the stream holds none
bool ReadFormatTag(Stream *in, String &tag, bool open = true);
// Reads a tag and tells whether it is the expected one
bool AssertFormatTag(Stream *in, const String &tag, bool open = true);
// The same, with the error kSvgErr_InconsistentFormat ("Mismatching tag: <tag> (<info>).") if it is not
bool AssertFormatTagStrict(Stream *in, HSaveError &err, const String &tag, const String &info, bool open = true);
inline bool AssertFormatTagStrict(Stream *in, HSaveError &err, const String &tag, bool open = true)
{
    return AssertFormatTagStrict(in, err, tag, String(), open);
}
// Gives read the data of a block or a component, which begins at the stream's position (data_offset): data_size bytes,
// or, with deflated, data_size bytes of deflated data that inflate to uncompressed_size, which read is then given
// through an inflating stream; read's second argument is the size of what it is given. With read_to_end the data that
// read leaves is read past. Errors: read's own; kSvgErr_ComponentUncompressedSizeMismatch if the deflated data do not
// inflate to uncompressed_size; kSvgErr_ComponentSizeMismatch if the stream is not left at the end of the data.
HSaveError ReadFramedData(Stream *in, soff_t data_offset, uint32_t data_size, uint32_t uncompressed_size, bool deflated,
                          bool read_to_end, const std::function<HSaveError(Stream *data, soff_t size)> &read);
// Asserts that a count read from a save does not exceed the engine's limit (kSvgErr_IncompatibleEngine)
bool AssertCompatLimit(HSaveError &err, int count, int max_count, const char *content_name);
// Handles a difference between the save and the game by the restore's flags (SaveRestorationFlags): an error
// (kSvgErr_GameContentAssertion), or the result's mismatch flag and its first mismatch message
bool HandleGameContentMismatch(HSaveError &err, const uint32_t new_val, const uint32_t original_val,
                               const String &error_text, SaveRestoreResult &result);
// Tests a match between the game's count of something and the save's (record_count takes the save's), handles a
// mismatch with HandleGameContentMismatch: "Mismatching number of <content_name> (game: N, save: M)."
bool AssertGameContent(HSaveError &err, const uint32_t new_val, const uint32_t original_val, const char *content_name,
                       SaveRestoreResult &result, uint32_t &record_count);
// The same for a count inside one object: "Mismatching number of <content_name>, <obj_type> #<obj_id> (...)."
bool AssertGameObjectContent(HSaveError &err, const uint32_t new_val, const uint32_t original_val,
                             const char *content_name, const char *obj_type, const uint32_t obj_id,
                             SaveRestoreResult &result, uint32_t &record_count);
// The same for a count inside an object of an object: "..., <obj1_type> #<obj1_id>, <obj2_type> #<obj2_id> (...)."
bool AssertGameObjectContent2(HSaveError &err, const uint32_t new_val, const uint32_t original_val,
                              const char *content_name, const char *obj1_type, const uint32_t obj1_id,
                              const char *obj2_type, const uint32_t obj2_id, SaveRestoreResult &result,
                              uint32_t &record_count);

// The reader of a block of bytes (savegame_blocks.cpp): the data at version, of data_size bytes (as ReadFramedData gives
// it), read into the current game and r_data
using ByteBlockReadFn = HSaveError (*)(Stream *in, int32_t version, soff_t data_size, const PreservedParams &pp,
                                       RestoredData &r_data);
// The reader and the prescan of a block of bytes (Prescan null for a block that a prescan reads past)
struct ByteBlockReader
{
    ByteBlockReadFn Read = nullptr;
    ByteBlockReadFn Prescan = nullptr;
};
namespace SavegameBlocks
{
// The reader and the prescan of the block of bytes of that name whose selection flags are these ("Dynamic Sprites" has
// two); null functions if there is no such block. The legacy reader is its one user: a legacy component of that name
// holds the same bytes (SavegameComponents::ReadAll).
ByteBlockReader FindByteBlock(const String &name, SaveCmpSelection selection);
} // namespace SavegameBlocks

// Reads the game data of a save, which the stream holds at its position, by the reader of its format: the blocks
// (SavegameBlocks::ReadAll) or the legacy components (SavegameComponents::ReadAll)
HSaveError ReadGameData(Stream *in, const SaveDataFormat &format, SaveCmpSelection select_cmp,
                        const PreservedParams &pp, RestoredData &r_data);
// Prescans the game data of a save in the same way (SavegameBlocks::PrescanAll, SavegameComponents::PrescanAll)
HSaveError PrescanGameData(Stream *in, const SaveDataFormat &format, SaveCmpSelection select_cmp,
                           const PreservedParams &pp, RestoredData &r_data);
// Gives a game that a save of an older revision was read into what that revision meant otherwise: the one place for a
// meaning that changed under an unchanged name, a step per revision in order (if (saved < kSaveRev_X) ...). A legacy save
// counts as kSaveRev_Legacy. ReadSaveIntoGame calls it once the save is read.
void UpgradeRestoredGame(Game &game, SaveRevision saved);

// The steps of a restore that the tests run on their own (RestoreGameState runs them all; savegame.cpp):
//
// Fills the preserved parameters from the current game: the sizes of the scripts' global data. The current game must
// have its global script.
void FillPreservedParams(PreservedParams &pp);
// Clears what a restore has always cleared before reading a save, on a game started for it (StartGame), which must be
// the current one: its room viewports and cameras and its managed objects (the save's pool is read with the saved
// handles; RegisterMissingManagedObjects registers the static objects that it lacks once the save is read), and the
// script shaders' numbers. A new game has nothing else that a restore into the running game cleared.
void ClearForRestore(Game &game);
// Starts a new game, which must be the current one (made so aside, CurrentGameScope), as the game that a save is read
// into: StartGame, with the engine's configuration and debug mode, then ClearForRestore. A restore reads into such a
// game (ReadSaveIntoGame) and a save compares with one (StartSaveBaseline), so that what the writer leaves out is what
// the reader's game has.
Common::HError StartGameToReadInto(Game &game);
// Starts the baseline of a save (SavegameBlocks::WriteAll): a new game on the running game's definition
// (Game::NewOnSameDefinition), started by StartGameToReadInto, made current only for that; the caller ends it (EndGame).
// Null if it cannot be started, with a warning in the log: the save is then written whole.
std::unique_ptr<Game> StartSaveBaseline(const Game &running);
// Reads a save into a new game on the running game's definition (Game::NewOnSameDefinition), aside: the game is
// started as StartGameToReadInto starts it; the components that the selection leaves out and
// that a restore keeps (kSaveCmp_KeptWhenNotRestored) are written from the running game and read into it; then the save
// is read into it (ReadGameData, by the reader of the save's format), the plugins' data and the loop counter only kept
// in r_data, and the steps of UpgradeRestoredGame run for the save's revision; a saved cursor (r_data's CursorID and
// CursorMode) outside the game's cursors is an error (kSvgErr_InconsistentData); the rooms' script names are checked
// against the room files (CheckRestoredRoomNames, with ReadRoomFileScriptNames); then it is given the scripts' global
// data to take into the script instances (Game::ScriptData): the save's, and the running game's where the save has
// none. The running game, which must be the current one, is not changed, nor is anything that the engine shows, plays
// or exports; an error leaves the new game to be ended (EndGame).
HSaveError ReadSaveIntoGame(Stream *in, const SaveDataFormat &format, SaveCmpSelection select_cmp,
                            const PreservedParams &pp, RestoredData &r_data, Game &running, Game &incoming);
// Reads the script names of a room's entities into a definition, from the room file of room room_id
// (ReadRoomFileScriptNames, game/world/room.h); an error if the file cannot be opened or read
using RoomNamesReader = std::function<Common::HError(int room_id, Common::RoomDef &def)>;
// Checks the script names of the room states that a save was read into the game with (ReadSaveIntoGame, before the games
// exchange their contents) against the room files', which read_names gives without the rooms' images: every room state
// of the game if the selection takes kSaveCmp_Rooms, the temporary room's state (Room::TempState) if it takes
// kSaveCmp_ThisRoom and the saved room has no state of its own (r_data.Room is MAX_ROOMS or more). For a save that
// holds names (r_data.HasRoomNames) a state whose entity has another name than the room file's at an index that both
// have is an error (ScriptNameMismatch, the list named "Room 5 Objects", "Room 5 Hotspots", "Room 5 Regions", "Room 5
// Walkable Areas", "Room 5 Walk-behinds"); then every state's entities take the room file's names (GiveRoomNames), so
// that a state read from a save without names has them when the next save is written. A room whose file cannot be read
// is a warning in the log, and its state is neither checked nor given names.
HSaveError CheckRestoredRoomNames(Game &game, SaveCmpSelection select_cmp, const RestoredData &r_data,
                                  const RoomNamesReader &read_names);
// Gives the restored game, before the games exchange their contents, the running game's values of what a save does
// not hold: the offsets of the buttons' images (the "GUI" block is carried, it has no field for them), and options:
// without has_options (a legacy save, which holds the first 40 and OPT_LIPSYNCTEXT), every option above
// OPT_HIGHESTOPTION_321 but OPT_LIPSYNCTEXT; with it (RestoredData::HasOptions), only OPT_SAVECOMPONENTSIGNORE, which
// governed this restore, and OPT_AUTOTRANSPARSERSAID, which the translation in use sets (ApplyTranslation). Everything
// else that no block holds has a new game's value. What describes the process and the screen rather than a
// play-through is not in a Game (EngineServices).
void KeepAcrossRestore(const Game &running, Game &incoming, bool has_options);
// Gives the game's room cameras and viewports the state that the save holds of them (r_data's Cameras and Viewports,
// made by the "Game State" block's reader): position and size, which the current room clamps, lock, rotation, pivot,
// shader, z-order, visibility and the viewports' camera links. A shader handle is taken as the save holds it: the save's
// managed pool counts the reference the camera or the viewport holds. The game must be the current one; a restore calls
// it once the restored room is loaded.
void RestoreViewportsAndCameras(Game &game, const RestoredData &r_data);

} // namespace Engine
} // namespace AGS
