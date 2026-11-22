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
// The blocks of the save format of the revisions (savegame_blocks.h).
//
// The list: "<Blocks>", the blocks, "</Blocks>". A block: "<Name>", its header of four int32 (the header's size, the
// flags (kBlock_Deflate), the data's size, the data's size inflated), the data, "</Name>". A block that the selection
// leaves out is read past by its size; a name that the engine does not know is an error.
//
// A block of records starts with the schema of the record types it holds (RecordSchema), then holds the values. No value
// of the game is written outside a record but the counts, indices and numbers of the layouts below, and the bitmaps of
// "Loaded Room State". Numbers outside records are those of RecordOutput: a count that tells how many items follow
// (WriteCount), any other number (a length, an index, a room number, a flag) as an Int (WriteInt).
// - A record set holds an object's records: the count of records, then each record as its type's position in the
//   schema and the record. A reader takes the records of the types it knows and reads past the others, so a type
//   added to a block, or one that the block no longer has, needs no reader code.
// - An entity list: the list's length in the saved game; for views each view's loop count and each loop's frame count,
//   for dialogs each dialog's option count (what RestoredSaveInfo gives a script, and what the reader asserts against
//   the game); for the characters, inventory items, dialogs and mouse cursors the script name of every object of the
//   saved list, written or left out (the reader checks them against the game's, see "The entity lists" below); the
//   schema; the count of the objects written; each object as its index in the list and its
//   record set.
//   The reader takes any subset of the objects in any order: an object that a save does not hold keeps the game's
//   state, which is a new game's (ReadSaveIntoGame). The writer leaves out an object equal to a new game's when it is
//   given one to compare with (WriteAll's baseline).
// - A room state: the count of its objects (the reader makes the state's object list of that length before it reads the
//   record, as a list of records keeps its length when it is read), then its record set {RoomEntityNames, RoomState}:
//   the script names of its entities (SavedRoomNames; the reader checks them against the room files, see
//   CheckRestoredRoomNames), then the state.
// - "Room States": the schema; the count of the states written (the rooms visited); each state as its room number and
//   a room state.
// - "Loaded Room State": the number of the room the save was made in (a prescan reads it and stops; below 0 nothing
//   follows); the schema (for a room with a state of its own, of the LoadedRoomAreas record alone); the count of the
//   room's backgrounds, each as a flag (1 if the game changed it) and, if set, the bitmap as WriteBitmap writes it, not
//   compressed (savegame.cpp: three int32 and the pixels; the reader checks
//   the size that it states against what the block has left before it makes the bitmap); the count of the masks, each
//   alike; a record set {LoadedRoomAreas}; then, for a room without a state of its own (a number of MAX_ROOMS or more),
//   the temporary room's state as a room state.
// - "Move Lists": the length of the game's list of move lists (empty slots included); the schema; the count of the lists
//   written (the ones that are not empty); each as its index and its record set {MoveList}.
// - "Overlays": the schema; the count of the overlays; each as its record set {Overlay}, whose ID is a field.
//   "AnimatedOverlays": the same with {AnimatedOverlay}.
// A new game has no overlay, move list or room state: these blocks write every object that exists, with no baseline. A
// list block that writes no object writes an empty schema in the place of its schema (kEmptySchemaWithoutObjects).
//
// The "GUI" block and the blocks that stay bytes (the dynamic sprites and surfaces, the scripts, the managed pool, the
// RTTI, the plugins' data) are carried: the legacy component's bytes at its last version, written and read by its
// functions (SavegameComponents::FindCarriedComponent). This engine reads saves of kSaveRev_LowestSupported on, in which
// every other block holds records.
//
// The blocks of records read from memory: their data is read, inflated if it is deflated, into a buffer of the size
// that the header gives, and the readers are given a VectorStream on it, which tells RecordInput how much is left.
//
//=============================================================================
#include "game/save/savegame_blocks.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

#include "debug/out.h"
#include "game/audio/audio.h"
#include "game/audio/audio_clip.h"
#include "game/audio_clip_type_def.h"
#include "game/character_def.h"
#include "game/dialog/dialog.h"
#include "game/dialog_def.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/inventory_item_def.h"
#include "game/mouse_cursor_def.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/render/viewport.h"
#include "game/room_def.h"
#include "game/room_limits.h"
#include "game/save/savegame_components.h"
#include "game/save/savegame_internal.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "game/world/move_list.h"
#include "game/world/room_context.h"
#include "game/world/room_object.h"
#include "game/world/room_state.h"
#include "gfx/bitmap.h"
#include "media/audio/audio_system.h"
#include "media/audio/soundclip.h"
#include "util/deflatestream.h"
#include "util/field_table.h"
#include "util/memorystream.h"
#include "util/stream.h"

using namespace AGS::Common;

namespace AGS
{
namespace Engine
{

//-----------------------------------------------------------------------------
//
// What the blocks and the legacy components share (savegame_internal.h)
//
//-----------------------------------------------------------------------------

void WriteFormatTag(Stream *out, const String &tag, bool open)
{
    String full_tag = String::FromFormat(open ? "<%s>" : "</%s>", tag.GetCStr());
    out->Write(full_tag.GetCStr(), full_tag.GetLength());
}

bool ReadFormatTag(Stream *in, String &tag, bool open)
{
    if (in->ReadByte() != '<')
        return false;
    if (!open && in->ReadByte() != '/')
        return false;
    tag.Empty();
    while (!in->EOS())
    {
        char c = in->ReadByte();
        if (c == '>')
            return true;
        tag.AppendChar(c);
    }
    return false; // reached EOS before closing symbol
}

bool AssertFormatTag(Stream *in, const String &tag, bool open)
{
    String read_tag;
    if (!ReadFormatTag(in, read_tag, open))
        return false;
    return read_tag.Compare(tag) == 0;
}

bool AssertFormatTagStrict(Stream *in, HSaveError &err, const String &tag, const String &info, bool open)
{
    String read_tag;
    if (!ReadFormatTag(in, read_tag, open) || read_tag.Compare(tag) != 0)
    {
        err = new SavegameError(kSvgErr_InconsistentFormat,
                                info.IsEmpty()
                                    ? String::FromFormat("Mismatching tag: %s.", tag.GetCStr())
                                    : String::FromFormat("Mismatching tag: %s (%s).", tag.GetCStr(), info.GetCStr()));
        return false;
    }
    return true;
}

HSaveError ReadFramedData(Stream *in, soff_t data_offset, uint32_t data_size, uint32_t uncompressed_size, bool deflated,
                          bool read_to_end, const std::function<HSaveError(Stream *data, soff_t size)> &read)
{
    if (deflated)
    {
        auto deflate_s = std::make_unique<DeflateStream>(in->ReleaseStreamBase(), data_offset, data_offset + data_size);
        auto deflate_in = std::make_unique<Stream>(std::move(deflate_s));
        HSaveError err = read(deflate_in.get(), uncompressed_size);
        if (err && read_to_end)
            deflate_in->Seek(uncompressed_size, kSeekBegin);
        // the stream's base goes back to the caller's stream, whatever the read gave
        deflate_s.reset(dynamic_cast<DeflateStream *>(deflate_in->ReleaseStreamBase().release()));
        const uint32_t uncomp_data_sz = static_cast<uint32_t>(deflate_s->GetProcessedInput());
        in->AttachStreamBase(deflate_s->ReleaseStreamBase());
        if (!err)
            return err;
        if (uncomp_data_sz != uncompressed_size)
            return new SavegameError(kSvgErr_ComponentUncompressedSizeMismatch, "Expected: %u, actual: %u",
                                     uncompressed_size, uncomp_data_sz);
    }
    else
    {
        HSaveError err = read(in, data_size);
        if (!err)
            return err;
        if (read_to_end)
            in->Seek(data_offset + data_size, kSeekBegin);
    }

    // Test that we have reached an expected position in stream
    if (in->GetPosition() - data_offset != data_size)
        return new SavegameError(kSvgErr_ComponentSizeMismatch, "Expected: %jd, actual: %jd",
                                 static_cast<intmax_t>(data_size),
                                 static_cast<intmax_t>(in->GetPosition() - data_offset));
    return HSaveError::None();
}

bool AssertCompatLimit(HSaveError &err, int count, int max_count, const char *content_name)
{
    if (count > max_count)
    {
        err = new SavegameError(kSvgErr_IncompatibleEngine, "Incompatible number of %s (count: %d, max: %d).",
                                content_name, count, max_count);
        return false;
    }
    return true;
}

bool HandleGameContentMismatch(HSaveError &err, const uint32_t new_val, const uint32_t original_val,
                               const String &error_text, SaveRestoreResult &result)
{
    SaveRestorationFlags &restore_flags = result.RestoreFlags;
    if (((new_val > original_val) && (restore_flags & kSaveRestore_AllowMismatchExtra) == 0) ||
        ((new_val < original_val) && (restore_flags & kSaveRestore_AllowMismatchLess) == 0))
    {
        err = new SavegameError(kSvgErr_GameContentAssertion, error_text);
        return false; // numbers mismatch, and not allowed to, fail
    }

    if (result.FirstMismatchError.IsEmpty())
        result.FirstMismatchError = error_text;
    Debug::Printf(kDbgMsg_Warn, "Restored save mismatches game: %s", error_text.GetCStr());

    // The save is read into a new game (ReadSaveIntoGame): an entity that the save lacks keeps its starting state; a
    // script module that the save does not hold, or the tail of one that the save holds shorter, keeps the running
    // game's data (the user's decision, 2026-11-18; before PLAN.md 5.11 step 2 such a save went through the reload of
    // the game file, which gave that data its compiled values)
    if (new_val > original_val)
        restore_flags = (SaveRestorationFlags)(restore_flags | kSaveRestore_ExtraDataInSave);
    else
        restore_flags = (SaveRestorationFlags)(restore_flags | kSaveRestore_MissingDataInSave);
    return true;
}

bool AssertGameContent(HSaveError &err, const uint32_t new_val, const uint32_t original_val, const char *content_name,
                       SaveRestoreResult &result, uint32_t &record_count)
{
    record_count = new_val;
    if (new_val == original_val)
        return true; // numbers match, success

    const String error_text =
        String::FromFormat("Mismatching number of %s (game: %u, save: %u).", content_name, original_val, new_val);
    return HandleGameContentMismatch(err, new_val, original_val, error_text, result);
}

bool AssertGameObjectContent(HSaveError &err, const uint32_t new_val, const uint32_t original_val,
                             const char *content_name, const char *obj_type, const uint32_t obj_id,
                             SaveRestoreResult &result, uint32_t &record_count)
{
    record_count = new_val;
    if (new_val == original_val)
        return true; // numbers match, success

    const String error_text = String::FromFormat("Mismatching number of %s, %s #%u (game: %u, save: %u).", content_name,
                                                 obj_type, obj_id, original_val, new_val);
    return HandleGameContentMismatch(err, new_val, original_val, error_text, result);
}

bool AssertGameObjectContent2(HSaveError &err, const uint32_t new_val, const uint32_t original_val,
                              const char *content_name, const char *obj1_type, const uint32_t obj1_id,
                              const char *obj2_type, const uint32_t obj2_id, SaveRestoreResult &result,
                              uint32_t &record_count)
{
    record_count = new_val;
    if (new_val == original_val)
        return true; // numbers match, success

    const String error_text =
        String::FromFormat("Mismatching number of %s, %s #%u, %s #%u (game: %u, save: %u).", content_name, obj1_type,
                           obj1_id, obj2_type, obj2_id, original_val, new_val);
    return HandleGameContentMismatch(err, new_val, original_val, error_text, result);
}

//-----------------------------------------------------------------------------
//
// The tables of the records that have no table of their own (savegame_internal.h). Their names are names of the save
// format: they stay when the C++ names change.
//
//-----------------------------------------------------------------------------

namespace
{

constexpr FieldRow<SavedGameInfo> kSavedGameInfoFields[] = {
    Field<&SavedGameInfo::GameInfo>("GameInfo"),
};
static_assert(FieldsCoverStruct(kSavedGameInfoFields), "SavedGameInfo: a field has no row in kSavedGameInfoFields");

constexpr FieldRow<SavedGameValues> kSavedGameValuesFields[] = {
    Field<&SavedGameValues::Options>("Options"),
    Field<&SavedGameValues::PlayerCharacterID>("PlayerCharacterID"),
    Field<&SavedGameValues::DialogBulletSprite>("DialogBulletSprite"),
    Field<&SavedGameValues::InventoryCursorHotspotSprite>("InventoryCursorHotspotSprite"),
    Field<&SavedGameValues::InventoryCursorHotspotColor>("InventoryCursorHotspotColor"),
    Field<&SavedGameValues::InventoryCursorHotspotCrossColor>("InventoryCursorHotspotCrossColor"),
    Field<&SavedGameValues::DefaultLipSyncFrame>("DefaultLipSyncFrame"),
    Field<&SavedGameValues::Palette>("Palette"),
    Field<&SavedGameValues::FramesPerSecond>("FramesPerSecond"),
    Field<&SavedGameValues::LoopCounter>("LoopCounter"),
    Field<&SavedGameValues::IfacePopped>("IfacePopped"),
    Field<&SavedGameValues::Paused>("Paused"),
    Field<&SavedGameValues::CursorMode>("CursorMode"),
    Field<&SavedGameValues::CursorLook>("CursorLook"),
    Field<&SavedGameValues::MouseOnIface>("MouseOnIface"),
    Field<&SavedGameValues::IsAutoRoomViewport>("IsAutoRoomViewport"),
};
static_assert(FieldsCoverStruct(kSavedGameValuesFields),
              "SavedGameValues: a field has no row in kSavedGameValuesFields");

constexpr FieldRow<SavedRoomValues> kSavedRoomValuesFields[] = {
    Field<&SavedRoomValues::ScriptFinished>("ScriptFinished"),
    Field<&SavedRoomValues::LoadedWidth>("LoadedWidth"),
    Field<&SavedRoomValues::LoadedHeight>("LoadedHeight"),
    Field<&SavedRoomValues::AnimBackgroundDelay>("AnimBackgroundDelay"),
    Field<&SavedRoomValues::BgFrame>("BgFrame"),
    Field<&SavedRoomValues::BgFrameLocked>("BgFrameLocked"),
    Field<&SavedRoomValues::WalkableAreasOn>("WalkableAreasOn"),
    Field<&SavedRoomValues::EnteredAtX>("EnteredAtX"),
    Field<&SavedRoomValues::EnteredAtY>("EnteredAtY"),
    Field<&SavedRoomValues::EnteredEdge>("EnteredEdge"),
};
static_assert(FieldsCoverStruct(kSavedRoomValuesFields),
              "SavedRoomValues: a field has no row in kSavedRoomValuesFields");

constexpr FieldRow<SavedAudioChannelCounts> kSavedAudioChannelCountsFields[] = {
    Field<&SavedAudioChannelCounts::TotalChannels>("TotalChannels"),
    Field<&SavedAudioChannelCounts::GameChannels>("GameChannels"),
};
static_assert(FieldsCoverStruct(kSavedAudioChannelCountsFields),
              "SavedAudioChannelCounts: a field has no row in kSavedAudioChannelCountsFields");

using CameraData = RestoredData::CameraData;
constexpr FieldRow<CameraData> kCameraDataFields[] = {
    // the camera's position in the list, which the reader gives it
    Field<&CameraData::ID>("ID", FieldRole::Derived),
    Field<&CameraData::Flags>("Flags"),
    Field<&CameraData::Left>("Left"),
    Field<&CameraData::Top>("Top"),
    Field<&CameraData::Width>("Width"),
    Field<&CameraData::Height>("Height"),
    Field<&CameraData::ShaderID>("ShaderID"),
    Field<&CameraData::ShaderHandle>("ShaderHandle"),
    Field<&CameraData::Rotation>("Rotation"),
    Field<&CameraData::Pivot>("Pivot"),
    Field<&CameraData::PivotOffset>("PivotOffset"),
};
static_assert(FieldsCoverStruct(kCameraDataFields), "CameraData: a field has no row in kCameraDataFields");

using ViewportData = RestoredData::ViewportData;
constexpr FieldRow<ViewportData> kViewportDataFields[] = {
    // the viewport's position in the list, which the reader gives it
    Field<&ViewportData::ID>("ID", FieldRole::Derived),
    Field<&ViewportData::Flags>("Flags"),
    Field<&ViewportData::Left>("Left"),
    Field<&ViewportData::Top>("Top"),
    Field<&ViewportData::Width>("Width"),
    Field<&ViewportData::Height>("Height"),
    Field<&ViewportData::ZOrder>("ZOrder"),
    Field<&ViewportData::CamID>("CamID"),
    Field<&ViewportData::ShaderID>("ShaderID"),
    Field<&ViewportData::ShaderHandle>("ShaderHandle"),
};
static_assert(FieldsCoverStruct(kViewportDataFields), "ViewportData: a field has no row in kViewportDataFields");

using ChannelInfo = RestoredData::ChannelInfo;
constexpr FieldRow<ChannelInfo> kChannelInfoFields[] = {
    Field<&ChannelInfo::ClipID>("ClipID"),
    Field<&ChannelInfo::FileName>("FileName"),
    Field<&ChannelInfo::BundlingType>("BundlingType"),
    Field<&ChannelInfo::AudioType>("AudioType"),
    Field<&ChannelInfo::Flags>("Flags"),
    Field<&ChannelInfo::Pos>("Pos"),
    Field<&ChannelInfo::Priority>("Priority"),
    Field<&ChannelInfo::Repeat>("Repeat"),
    Field<&ChannelInfo::Vol>("Vol"),
    Field<&ChannelInfo::VolAsPercent>("VolAsPercent"),
    Field<&ChannelInfo::Pan>("Pan"),
    Field<&ChannelInfo::Speed>("Speed"),
    Field<&ChannelInfo::XSource>("XSource"),
    Field<&ChannelInfo::YSource>("YSource"),
    Field<&ChannelInfo::MaxDist>("MaxDist"),
};
static_assert(FieldsCoverStruct(kChannelInfoFields), "ChannelInfo: a field has no row in kChannelInfoFields");

constexpr FieldRow<SavedRoomNames> kSavedRoomNamesFields[] = {
    Field<&SavedRoomNames::Objects>("Objects"),         Field<&SavedRoomNames::Hotspots>("Hotspots"),
    Field<&SavedRoomNames::Regions>("Regions"),         Field<&SavedRoomNames::WalkAreas>("WalkAreas"),
    Field<&SavedRoomNames::WalkBehinds>("WalkBehinds"),
};
static_assert(FieldsCoverStruct(kSavedRoomNamesFields), "SavedRoomNames: a field has no row in kSavedRoomNamesFields");

constexpr FieldRow<SavedLoadedRoomAreas> kSavedLoadedRoomAreasFields[] = {
    Field<&SavedLoadedRoomAreas::RegionLights>("RegionLights"),
    Field<&SavedLoadedRoomAreas::RegionTints>("RegionTints"),
    Field<&SavedLoadedRoomAreas::WalkAreaScalingFar>("WalkAreaScalingFar"),
    Field<&SavedLoadedRoomAreas::WalkAreaScalingNear>("WalkAreaScalingNear"),
};
static_assert(FieldsCoverStruct(kSavedLoadedRoomAreasFields),
              "SavedLoadedRoomAreas: a field has no row in kSavedLoadedRoomAreasFields");

// The script names of a list of a room's entities, in its order
template <typename Entities>
std::vector<String> ScriptNamesOf(const Entities &entities)
{
    std::vector<String> names;
    for (const RoomObjectBase &entity : entities)
        names.push_back(entity.ScriptName);
    return names;
}

// Gives the entities of a list the names, for the indices that both have
template <typename Entities>
void GiveScriptNames(const std::vector<String> &names, Entities &entities)
{
    size_t i = 0;
    for (RoomObjectBase &entity : entities)
    {
        if (i >= names.size())
            return;
        entity.ScriptName = names[i++];
    }
}

} // namespace

FieldTable<SavedGameInfo> SavedGameInfo::Fields()
{
    return {"GameInfo", kSavedGameInfoFields};
}

FieldTable<SavedGameValues> SavedGameValues::Fields()
{
    return {"GameValues", kSavedGameValuesFields};
}

FieldTable<SavedRoomValues> SavedRoomValues::Fields()
{
    return {"RoomValues", kSavedRoomValuesFields};
}

FieldTable<SavedAudioChannelCounts> SavedAudioChannelCounts::Fields()
{
    return {"AudioChannelCounts", kSavedAudioChannelCountsFields};
}

FieldTable<RestoredData::CameraData> RestoredData::CameraData::Fields()
{
    return {"Camera", kCameraDataFields};
}

FieldTable<RestoredData::ViewportData> RestoredData::ViewportData::Fields()
{
    return {"Viewport", kViewportDataFields};
}

FieldTable<RestoredData::ChannelInfo> RestoredData::ChannelInfo::Fields()
{
    return {"AudioChannel", kChannelInfoFields};
}

FieldTable<SavedRoomNames> SavedRoomNames::Fields()
{
    return {"RoomEntityNames", kSavedRoomNamesFields};
}

FieldTable<SavedLoadedRoomAreas> SavedLoadedRoomAreas::Fields()
{
    return {"LoadedRoomAreas", kSavedLoadedRoomAreasFields};
}

SavedRoomNames RoomNamesOf(const RoomState &state)
{
    SavedRoomNames names;
    names.Objects = ScriptNamesOf(state.Objects);
    names.Hotspots = ScriptNamesOf(state.Hotspots);
    names.Regions = ScriptNamesOf(state.Regions);
    names.WalkAreas = ScriptNamesOf(state.WalkAreas);
    names.WalkBehinds = ScriptNamesOf(state.WalkBehinds);
    return names;
}

SavedRoomNames RoomNamesOf(const RoomDef &def)
{
    SavedRoomNames names;
    names.Objects = ScriptNamesOf(def.Objects);
    names.Hotspots = ScriptNamesOf(def.Hotspots);
    names.Regions = ScriptNamesOf(def.Regions);
    names.WalkAreas = ScriptNamesOf(def.WalkAreas);
    names.WalkBehinds = ScriptNamesOf(def.WalkBehinds);
    return names;
}

void GiveRoomNames(const SavedRoomNames &names, RoomState &state)
{
    GiveScriptNames(names.Objects, state.Objects);
    GiveScriptNames(names.Hotspots, state.Hotspots);
    GiveScriptNames(names.Regions, state.Regions);
    GiveScriptNames(names.WalkAreas, state.WalkAreas);
    GiveScriptNames(names.WalkBehinds, state.WalkBehinds);
}

HSaveError ScriptNameMismatch(const String &list, size_t index, const String &saved, const String &in_game)
{
    return new SavegameError(kSvgErr_GameContentAssertion,
                             "Mismatching %s: #%zu is \"%s\" in the save and \"%s\" in the game.", list.GetCStr(),
                             index, saved.GetCStr(), in_game.GetCStr());
}

namespace
{

//-----------------------------------------------------------------------------
//
// Records, record sets and entity lists
//
//-----------------------------------------------------------------------------

// A function that adds the record types of a struct that a block stores to the block's schema; returns the address of
// the struct's rows, which tells two tables of one name apart (SavegameBlocks::DescribeBlocks)
using DescribeFn = const void *(*)(RecordSchema &schema);

// What a block's writer takes from its caller, which the game ring does not reach
struct WriteContext
{
    uint32_t LoopCounter = 0u; // the engine's (main/game_run.cpp)
    // The game whose objects of the entity lists the current game's are compared with (SavegameBlocks::WriteAll); null:
    // every object is written
    const Game *Baseline = nullptr;
};

// The error of a block whose records cannot be read
HSaveError RecordError(const RecordInput &in)
{
    return new SavegameError(kSvgErr_InconsistentData, in.Error());
}

HSaveError SchemaError()
{
    return new SavegameError(kSvgErr_InconsistentData, "The block's record types cannot be read.");
}

// The position of a record type in a schema, by which a record set names it
int64_t TypeIndex(const RecordSchema &schema, const char *name)
{
    for (size_t i = 0; i < schema.GetCount(); ++i)
    {
        if (schema.GetType(i).Name == name)
            return static_cast<int64_t>(i);
    }
    assert(!"the block writes a record of a type that its schema does not describe");
    return -1;
}

// Writes a record of a record set: its type's position in the schema, then the object's saved fields
template <typename T>
void WriteSetRecord(const T &object, const RecordSchema &schema, RecordOutput &out)
{
    out.WriteInt(TypeIndex(schema, T::Fields().Name));
    WriteRecord<T>(object, out);
}

// The same for a part of a struct: the saved fields that the schema's type of the struct lists (AddRecordTypePart)
template <typename T>
void WriteSetRecordPart(const T &object, const RecordSchema &schema, RecordOutput &out)
{
    const char *name = T::Fields().Name;
    out.WriteInt(TypeIndex(schema, name));
    WriteRecord<T>(object, out, *schema.Find(name));
}

// Reads a record set: read(type) reads a record of the type into its object and returns true, or returns false for a
// type that it does not take, whose record is read past
template <typename ReadFn>
void ReadRecordSet(RecordInput &in, ReadFn read)
{
    const uint64_t count = in.ReadCount();
    for (uint64_t i = 0; i < count && in.Ok(); ++i)
    {
        const int64_t index = in.ReadInt();
        if (!in.Ok())
            return;
        const RecordSchema &schema = in.GetSchema();
        if (index < 0 || static_cast<uint64_t>(index) >= schema.GetCount())
        {
            in.Fail(String::FromFormat("a record of type #%lld, which the schema does not describe",
                                       static_cast<long long>(index)));
            return;
        }
        const RecordType &type = schema.GetType(static_cast<size_t>(index));
        if (!read(type))
            in.Skip(ValueShape::RecordOf(type.Name));
    }
}

// Reads a record of a record set into the object if the record's type is T's; tells whether it was
template <typename T>
bool ReadIfType(T &object, RecordInput &in, const RecordType &type)
{
    if (type.Name.Compare(T::Fields().Name) != 0)
        return false;
    ReadRecord<T>(object, in, type);
    return true;
}

// Reads a number that the layout holds as an Int and that a count of the game has to hold (a list's length, a view's
// loop count): an error if it is negative or does not fit
uint32_t ReadLayoutCount(RecordInput &in)
{
    const int64_t number = in.ReadInt();
    if (in.Ok() && (number < 0 || number > static_cast<int64_t>(UINT32_MAX)))
        in.Fail(String::FromFormat("a count of %lld", static_cast<long long>(number)));
    return in.Ok() ? static_cast<uint32_t>(number) : 0u;
}

// Reads the objects of an entity list: the count of the objects written, then each object's index in the list and its
// record set. read(index, type) reads a record of the object at index (ReadRecordSet); done(index) runs once its set is
// read. An object whose index the game's list (game_count) does not have is read past: the length that the block
// asserted before lets a save have more objects than the game only if the restore allows it. An index outside the
// saved list (saved_count) is an error.
template <typename ReadFn, typename DoneFn>
void ReadListObjects(RecordInput &in, uint32_t saved_count, size_t game_count, ReadFn read, DoneFn done)
{
    const uint64_t count = in.ReadCount();
    for (uint64_t i = 0; i < count && in.Ok(); ++i)
    {
        const int64_t index = in.ReadInt();
        if (!in.Ok())
            return;
        if (index < 0 || index >= static_cast<int64_t>(saved_count))
        {
            in.Fail(String::FromFormat("an object #%lld of a list of %u", static_cast<long long>(index), saved_count));
            return;
        }
        const size_t at = static_cast<size_t>(index);
        in.EnterItem(at);
        ReadRecordSet(in, [&](const RecordType &type) { return at < game_count && read(at, type); });
        if (in.Ok() && at < game_count)
            done(at);
        in.Leave();
    }
}

void NoFinish(size_t) {}

// Whether the schema's type of that name has a field of that name
bool SavedTypeHasField(const RecordSchema &schema, const char *type_name, const char *field_name)
{
    const RecordType *type = schema.Find(type_name);
    if (!type)
        return false;
    return std::any_of(type->Fields.begin(), type->Fields.end(),
                       [field_name](const RecordType::Field &field) { return field.Name == field_name; });
}

// Adds T's record type to a schema: the form of a block's list of the structs it stores
template <typename T>
const void *Describe(RecordSchema &schema)
{
    AddRecordType<T>(schema);
    return T::Fields().Rows;
}

// The record types of an object of an entity list, stated once per list (CharacterRecords and the others below): the
// block's schema is described from them (DescribeWith), an object's record set is written from them (WriteSet), the
// object is compared with the baseline's by them (SavedEqual) and read by them (Read). A record type added to an object
// goes here, and so into the comparison too: a type that the comparison missed would leave a played object out of the
// save, and its state would be lost without a word.
template <typename... Records>
struct EntityRecords
{
    // The functions that add the record types to a block's schema, followed by the block's other ones
    template <typename... More>
    static constexpr std::array<DescribeFn, sizeof...(Records) + sizeof...(More)> DescribeWith(More... more)
    {
        return {{&Describe<Records>..., more...}};
    }

    // Writes an object's record set: a record of each type
    template <typename Object>
    static void WriteSet(const Object &object, const RecordSchema &schema, RecordOutput &rec)
    {
        rec.WriteCount(sizeof...(Records));
        (WriteSetRecord<Records>(object, schema, rec), ...);
    }

    // Tells whether two objects' record sets are written alike (SavedFieldsEqual of each type). Floats are compared with
    // ==: a field at -0.0 against the baseline's 0.0 counts as equal, and the object, left out, comes back with 0.0; a
    // NaN equals nothing, so its object is always written.
    template <typename Object>
    static bool SavedEqual(const Object &a, const Object &b)
    {
        return (SavedFieldsEqual<Records>(a, b) && ...);
    }

    // Reads a record of an object's record set into the object if its type is one of these (ReadRecordSet)
    template <typename Object>
    static bool Read(Object &object, RecordInput &in, const RecordType &type)
    {
        return (ReadIfType<Records>(object, in, type) || ...);
    }
};

// Whether a block that holds nothing but a list of objects (an entity list, the overlays, their animations, the room
// states, the move lists) writes an empty schema (no record type) in the place of its schema when it writes no object: its reader then has no record to read, and reads an empty schema as any
// other (RecordSchema::Read). Kept for what it saves (PLAN.md 5.12 step 2, measured on a save of a game in play).
const bool kEmptySchemaWithoutObjects = true;

// The list of the baseline game that a block compares the current game's list with; null without a baseline
template <typename List>
const List *BaselineList(const WriteContext &context, List Game::*list)
{
    return context.Baseline ? &(context.Baseline->*list) : nullptr;
}

// The indices of the objects of an entity list that a block writes, of the first count: every one without a baseline;
// with one, those whose record sets differ from that of the baseline's object of the same index (Records::SavedEqual),
// and any that the baseline's list does not have. Whole objects only: an object that differs in one field is written
// with all its records, so that a restore gives it the saved state whole, never a mix of the save and the definition.
template <typename Records, typename Object>
std::vector<size_t> ObjectsToWrite(const std::vector<Object> &objects, size_t count,
                                   const std::vector<Object> *baseline)
{
    std::vector<size_t> written;
    written.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        if (!baseline || i >= baseline->size() || !Records::SavedEqual(objects[i], (*baseline)[i]))
            written.push_back(i);
    }
    return written;
}

// Writes the schema of a block that holds nothing but a list of objects, at its place in the layout: an empty one when
// the block writes no object (written_count) and kEmptySchemaWithoutObjects is set
void WriteListSchema(const RecordSchema &schema, Stream *out, size_t written_count)
{
    if (written_count == 0 && kEmptySchemaWithoutObjects)
        RecordSchema().Write(out);
    else
        schema.Write(out);
}

// Writes the objects of an entity list that the block writes (ObjectsToWrite), after its length, counts and schema: their
// count, then each object's index and its record set (write(index))
template <typename WriteFn>
void WriteListObjects(RecordOutput &rec, const std::vector<size_t> &written, WriteFn write)
{
    rec.WriteCount(written.size());
    for (size_t i : written)
    {
        rec.WriteInt(static_cast<int64_t>(i));
        write(i);
    }
}

// The game state's rows that the "Audio" block holds, and those that the "GUI" block holds; the "Game State" block holds
// the others
bool IsAudioBlockRow(const char *name)
{
    return std::strcmp(name, "DefaultAudioTypeVolumes") == 0;
}

bool IsGameStateBlockRow(const char *name)
{
    return !IsAudioBlockRow(name) && std::strcmp(name, "GuiProperties") != 0 &&
           std::strcmp(name, "GuiControlProperties") != 0;
}

const void *DescribeGameStatePart(RecordSchema &schema)
{
    AddRecordTypePart<GameState>(schema, &IsGameStateBlockRow);
    return GameState::Fields().Rows;
}

const void *DescribeAudioVolumesPart(RecordSchema &schema)
{
    AddRecordTypePart<GameState>(schema, &IsAudioBlockRow);
    return GameState::Fields().Rows;
}

//-----------------------------------------------------------------------------
//
// "Game Info"
//
//-----------------------------------------------------------------------------

void WriteGameInfoBlock(const RecordSchema &schema, Stream *out, const WriteContext & /*context*/)
{
    RecordOutput rec(out);
    schema.Write(out);
    SavedGameInfo info;
    info.GameInfo = Game::Current().Def().GameInfo;
    rec.WriteCount(1);
    WriteSetRecord(info, schema, rec);
}

// The game's info is not the game's to change: it goes to RestoredData, for "validate_restored_save"
HSaveError ReadGameInfoBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                             RestoredData &r_data)
{
    RecordSchema schema;
    if (!schema.Read(in))
        return SchemaError();
    RecordInput rec(in, schema);
    SavedGameInfo info;
    ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(info, rec, type); });
    if (!rec.Ok())
        return RecordError(rec);
    r_data.DataCounts.GameInfo = std::move(info.GameInfo);
    return HSaveError::None();
}

const DescribeFn kGameInfoTypes[] = {&Describe<SavedGameInfo>};

//-----------------------------------------------------------------------------
//
// "Game State": GameState as a part (but the rows of the "Audio" and "GUI" blocks), the game's values outside it, the
// current room's play values, then the cameras and the viewports, each a record set
//
//-----------------------------------------------------------------------------

SavedGameValues TakeGameValues(const Game &game)
{
    SavedGameValues values;
    std::copy(std::begin(game.Options), std::end(game.Options), std::begin(values.Options));
    values.PlayerCharacterID = game.PlayerCharacterID;
    values.DialogBulletSprite = game.DialogBulletSprite;
    values.InventoryCursorHotspotSprite = game.InventoryCursorHotspotSprite;
    values.InventoryCursorHotspotColor = game.InventoryCursorHotspotColor;
    values.InventoryCursorHotspotCrossColor = game.InventoryCursorHotspotCrossColor;
    values.DefaultLipSyncFrame = game.DefaultLipSyncFrame;
    const uint8_t *palette = reinterpret_cast<const uint8_t *>(game.Palette);
    values.Palette.assign(palette, palette + sizeof(game.Palette));
    values.FramesPerSecond = game.FramesPerSecond;
    values.IfacePopped = game.IfacePopped;
    values.Paused = game.Paused;
    values.CursorMode = game.Cursor.Mode;
    values.CursorLook = game.Cursor.Look;
    values.MouseOnIface = game.MouseOnIface;
    values.IsAutoRoomViewport = game.Viewports.IsAutoRoomViewport();
    return values;
}

// Gives the game the values as the legacy reader gives them (ReadGameState): the options that a script may set (the
// others describe the game file, and the engine reads them as the game has them); the game speed, the loop counter and
// the cursor only to r_data, which the restored game is given when it is entered (EnterRestoredGame)
void ApplyGameValues(const SavedGameValues &values, Game &game, RestoredData &r_data)
{
    const auto restricted_opts = GameDef::GetRestrictedOptions();
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
    {
        if (std::find(restricted_opts.begin(), restricted_opts.end(), opt) == restricted_opts.end())
            game.Options[opt] = values.Options[opt];
    }
    game.PlayerCharacterID = values.PlayerCharacterID;
    game.DialogBulletSprite = values.DialogBulletSprite;
    game.InventoryCursorHotspotSprite = values.InventoryCursorHotspotSprite;
    game.InventoryCursorHotspotColor = values.InventoryCursorHotspotColor;
    game.InventoryCursorHotspotCrossColor = values.InventoryCursorHotspotCrossColor;
    game.DefaultLipSyncFrame = values.DefaultLipSyncFrame;
    std::memcpy(game.Palette, values.Palette.data(), std::min(values.Palette.size(), sizeof(game.Palette)));
    r_data.FPS = values.FramesPerSecond;
    r_data.LoopCounter = values.LoopCounter;
    game.IfacePopped = values.IfacePopped;
    game.Paused = values.Paused;
    r_data.CursorMode = values.CursorMode;
    r_data.CursorID = values.CursorLook;
    game.MouseOnIface = values.MouseOnIface;
    game.Viewports.SetAutoRoomViewport(values.IsAutoRoomViewport);
}

SavedRoomValues TakeRoomValues(const Room &room)
{
    SavedRoomValues values;
    values.ScriptFinished = room.ScriptFinished;
    values.LoadedWidth = room.LoadedWidth;
    values.LoadedHeight = room.LoadedHeight;
    values.AnimBackgroundDelay = room.AnimBackgroundDelay;
    values.BgFrame = room.BgFrame;
    values.BgFrameLocked = room.BgFrameLocked;
    std::copy(std::begin(room.WalkableAreasOn), std::end(room.WalkableAreasOn), std::begin(values.WalkableAreasOn));
    values.EnteredAtX = room.EnteredAtX;
    values.EnteredAtY = room.EnteredAtY;
    values.EnteredEdge = room.EnteredEdge;
    return values;
}

void ApplyRoomValues(const SavedRoomValues &values, Room &room)
{
    room.ScriptFinished = values.ScriptFinished;
    room.LoadedWidth = values.LoadedWidth;
    room.LoadedHeight = values.LoadedHeight;
    room.AnimBackgroundDelay = values.AnimBackgroundDelay;
    room.BgFrame = values.BgFrame;
    room.BgFrameLocked = values.BgFrameLocked;
    std::copy(std::begin(values.WalkableAreasOn), std::end(values.WalkableAreasOn), std::begin(room.WalkableAreasOn));
    room.EnteredAtX = values.EnteredAtX;
    room.EnteredAtY = values.EnteredAtY;
    room.EnteredEdge = values.EnteredEdge;
}

CameraData TakeCameraData(const Camera &cam)
{
    CameraData data;
    data.Flags = cam.IsLocked() ? kSvgCamPosLocked : 0;
    const Rect &rc = cam.GetRect();
    data.Left = rc.Left;
    data.Top = rc.Top;
    data.Width = rc.GetWidth();
    data.Height = rc.GetHeight();
    data.ShaderID = cam.GetShaderID();
    data.ShaderHandle = cam.GetShaderHandle();
    data.Rotation = cam.GetRotation();
    data.Pivot = cam.GetPivot();
    data.PivotOffset = cam.GetPivotOffset();
    return data;
}

ViewportData TakeViewportData(const Viewport &view)
{
    ViewportData data;
    data.Flags = view.IsVisible() ? kSvgViewportVisible : 0;
    const Rect &rc = view.GetRect();
    data.Left = rc.Left;
    data.Top = rc.Top;
    data.Width = rc.GetWidth();
    data.Height = rc.GetHeight();
    data.ZOrder = view.GetZOrder();
    auto cam = view.GetCamera();
    data.CamID = cam ? cam->GetID() : -1;
    data.ShaderID = view.GetShaderID();
    data.ShaderHandle = view.GetShaderHandle();
    return data;
}

const DescribeFn kGameStateTypes[] = {&DescribeGameStatePart, &Describe<SavedGameValues>, &Describe<SavedRoomValues>,
                                      &Describe<CameraData>, &Describe<ViewportData>};

void WriteGameStateBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    RecordOutput rec(out);
    schema.Write(out);
    rec.WriteCount(3);
    WriteSetRecordPart(game.Play, schema, rec);
    SavedGameValues values = TakeGameValues(game);
    values.LoopCounter = context.LoopCounter;
    WriteSetRecord(values, schema, rec);
    WriteSetRecord(TakeRoomValues(Room::Current()), schema, rec);
    rec.WriteCount(static_cast<uint64_t>(game.Viewports.GetRoomCameraCount()));
    for (int i = 0; i < game.Viewports.GetRoomCameraCount(); ++i)
    {
        rec.WriteCount(1);
        WriteSetRecord(TakeCameraData(*game.Viewports.GetRoomCamera(i)), schema, rec);
    }
    rec.WriteCount(static_cast<uint64_t>(game.Viewports.GetRoomViewportCount()));
    for (int i = 0; i < game.Viewports.GetRoomViewportCount(); ++i)
    {
        rec.WriteCount(1);
        WriteSetRecord(TakeViewportData(*game.Viewports.GetRoomViewport(i)), schema, rec);
    }
}

HSaveError ReadGameStateBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                              RestoredData &r_data)
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    RecordSchema schema;
    if (!schema.Read(in))
        return SchemaError();
    RecordInput rec(in, schema);
    // the game's values outside its state are read into their records from the game's own, so that a field that the
    // save lacks gives the game its value again
    SavedGameValues values = TakeGameValues(game);
    SavedRoomValues room_values = TakeRoomValues(room);
    ReadRecordSet(rec,
                  [&](const RecordType &type)
                  {
                      return ReadIfType(game.Play, rec, type) || ReadIfType(values, rec, type) ||
                             ReadIfType(room_values, rec, type);
                  });
    if (!rec.Ok())
        return RecordError(rec);
    ApplyGameValues(values, game, r_data);
    r_data.HasLoopCounter = SavedTypeHasField(schema, SavedGameValues::Fields().Name, "LoopCounter");
    r_data.HasOptions = SavedTypeHasField(schema, SavedGameValues::Fields().Name, "Options");
    ApplyRoomValues(room_values, room);

    // The camera and viewport objects are made here, as the managed pool's reader needs them; their state is applied
    // once the restored room is loaded, which clamps it to the room (RestoreViewportsAndCameras)
    const uint64_t cam_count = rec.ReadCount();
    for (uint64_t i = 0; i < cam_count && rec.Ok(); ++i)
    {
        CameraData cam;
        ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(cam, rec, type); });
        cam.ID = static_cast<int>(r_data.Cameras.size());
        game.Viewports.CreateRoomCamera();
        r_data.Cameras.push_back(cam);
    }
    const uint64_t view_count = rec.ReadCount();
    for (uint64_t i = 0; i < view_count && rec.Ok(); ++i)
    {
        ViewportData view;
        ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(view, rec, type); });
        view.ID = static_cast<int>(r_data.Viewports.size());
        game.Viewports.CreateRoomViewport();
        r_data.Viewports.push_back(view);
    }
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

//-----------------------------------------------------------------------------
//
// "Audio": the audio types as an entity list, then a record set of GameState as a part (its default volumes) and the
// channel counts, then the playing channels, each as its channel's index and a record set
//
//-----------------------------------------------------------------------------

ChannelInfo TakeChannelInfo(SoundClip &playback)
{
    ChannelInfo chan;
    chan.ClipID = playback.sourceClipID;
    chan.FileName = playback.fileName;
    chan.BundlingType = playback.bundlingType;
    chan.AudioType = playback.sourceClipType;
    chan.Flags = playback.is_paused() ? kSvgAudioPaused : 0;
    chan.Pos = playback.get_pos();
    chan.Priority = playback.priority;
    chan.Repeat = playback.repeat ? 1 : 0;
    chan.Vol = playback.get_volume255();
    chan.VolAsPercent = playback.get_volume100();
    chan.Pan = playback.get_panning();
    chan.Speed = playback.get_speed();
    chan.XSource = playback.xSource;
    chan.YSource = playback.ySource;
    chan.MaxDist = playback.maximumPossibleDistanceAway;
    return chan;
}

using AudioTypeRecords = EntityRecords<AudioClipTypeDef>;
constexpr auto kAudioTypes = AudioTypeRecords::DescribeWith(&DescribeAudioVolumesPart,
                                                            &Describe<SavedAudioChannelCounts>, &Describe<ChannelInfo>);

// The audio types are an entity list, whose objects equal to the baseline's are left out; the record sets after them
// and the channels are written whole: the block's schema serves them all
void WriteAudioBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    const std::vector<size_t> written = ObjectsToWrite<AudioTypeRecords>(
        game.AudioClipTypes, game.AudioClipTypes.size(), BaselineList(context, &Game::AudioClipTypes));
    RecordOutput rec(out);
    rec.WriteInt(static_cast<int64_t>(game.AudioClipTypes.size()));
    schema.Write(out);
    WriteListObjects(rec, written, [&](size_t i) { AudioTypeRecords::WriteSet(game.AudioClipTypes[i], schema, rec); });
    SavedAudioChannelCounts counts;
    counts.TotalChannels = TOTAL_AUDIO_CHANNELS;
    counts.GameChannels = game.GameChannelCount;
    rec.WriteCount(2);
    WriteSetRecordPart(game.Play, schema, rec);
    WriteSetRecord(counts, schema, rec);
    std::vector<int> playing;
    for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
    {
        if (AudioChans::GetChannelIfPlaying(i))
            playing.push_back(i);
    }
    rec.WriteCount(playing.size());
    for (int i : playing)
    {
        rec.WriteInt(i);
        rec.WriteCount(1);
        WriteSetRecord(TakeChannelInfo(*AudioChans::GetChannelIfPlaying(i)), schema, rec);
    }
}

// Reads the audio types and the record set after them; with prescan, the types are read past and the game is not
// changed. The channel counts are checked against this engine's.
HSaveError ReadAudioTypesAndCounts(RecordInput &rec, uint32_t type_count, bool prescan, SavedAudioChannelCounts &counts)
{
    Game &game = Game::Current();
    HSaveError err;
    ReadListObjects(
        rec, type_count, prescan ? size_t(0) : game.AudioClipTypes.size(), [&](size_t i, const RecordType &type)
        { return AudioTypeRecords::Read(game.AudioClipTypes[i], rec, type); }, &NoFinish);
    // The default volumes: one per audio type of the game. A record replaces the whole list; the game keeps its length
    // and takes the saved volumes of the types that both have, as the legacy reader did.
    std::vector<int> volumes = game.Play.DefaultAudioTypeVolumes;
    ReadRecordSet(rec, [&](const RecordType &type)
                  { return (!prescan && ReadIfType(game.Play, rec, type)) || ReadIfType(counts, rec, type); });
    if (!prescan)
    {
        std::vector<int> saved = std::move(game.Play.DefaultAudioTypeVolumes);
        game.Play.DefaultAudioTypeVolumes = std::move(volumes);
        std::copy_n(saved.begin(), std::min(saved.size(), game.Play.DefaultAudioTypeVolumes.size()),
                    game.Play.DefaultAudioTypeVolumes.begin());
    }
    if (!rec.Ok())
        return RecordError(rec);
    if (!AssertCompatLimit(err, counts.TotalChannels, TOTAL_AUDIO_CHANNELS, "System Audio Channels") ||
        !AssertCompatLimit(err, counts.GameChannels, MAX_GAME_CHANNELS, "Game Audio Channels"))
        return err;
    return HSaveError::None();
}

HSaveError ReadAudioBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/, RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    RecordSchema schema;
    RecordInput rec(in, schema);
    const uint32_t type_count = ReadLayoutCount(rec);
    if (!rec.Ok())
        return RecordError(rec);
    if (!AssertGameContent(err, type_count, game.AudioClipTypes.size(), "Audio Clip Types", r_data.Result,
                           r_data.DataCounts.AudioClipTypes))
        return err;
    if (!schema.Read(in))
        return SchemaError();
    SavedAudioChannelCounts counts;
    err = ReadAudioTypesAndCounts(rec, type_count, false, counts);
    if (!err)
        return err;

    const uint64_t playing = rec.ReadCount();
    for (uint64_t i = 0; i < playing && rec.Ok(); ++i)
    {
        const int64_t index = rec.ReadInt();
        if (rec.Ok() && (index < 0 || index >= counts.TotalChannels))
            rec.Fail(String::FromFormat("an audio channel #%lld of %d", static_cast<long long>(index),
                                        counts.TotalChannels));
        if (!rec.Ok())
            break;
        ChannelInfo &chan_info = r_data.AudioChans[static_cast<size_t>(index)];
        chan_info = ChannelInfo();
        ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(chan_info, rec, type); });
        if (chan_info.Pos < 0)
            chan_info.Pos = 0;
        // a clip the game does not have would fail the restore once the restored game is entered (RestoreAudio)
        if ((chan_info.ClipID >= 0) && (static_cast<size_t>(chan_info.ClipID) >= game.AudioClips.size()))
            return new SavegameError(kSvgErr_GameContentAssertion, "Invalid audio clip index: %d (clip count: %zu).",
                                     chan_info.ClipID, game.AudioClips.size());
    }
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError PrescanAudioBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                             RestoredData &r_data)
{
    HSaveError err;
    RecordSchema schema;
    RecordInput rec(in, schema);
    const uint32_t type_count = ReadLayoutCount(rec);
    if (!rec.Ok())
        return RecordError(rec);
    if (!AssertGameContent(err, type_count, Game::Current().AudioClipTypes.size(), "Audio Clip Types", r_data.Result,
                           r_data.DataCounts.AudioClipTypes))
        return err;
    if (!schema.Read(in))
        return SchemaError();
    SavedAudioChannelCounts counts;
    return ReadAudioTypesAndCounts(rec, type_count, true, counts);
}

//-----------------------------------------------------------------------------
//
// The entity lists: "Characters", "Inventory Items", "Dialogs", "Mouse Cursors", "Views"
//
// A save holds an object of a list under its index. The lists whose objects have script names, the characters, the
// inventory items, the dialogs and the mouse cursors, also hold the name of every object of the saved list as the
// saving game's definition has it, and the reader checks them against the game's definition (ReadListNames): a patch of
// the game that inserted, deleted or moved an object gives the indices other names, and the saved states would go to
// other objects without a word. The names are a check, not a key: an object is read by its index, as every other number
// in a save (a script's variables first) means the saving game's list. The other lists hold no names: the game data
// has none for a view or an audio type; the audio clip that a channel plays is a number of the "Audio" block's channel
// record; the GUIs are in a carried block, which gets names when it becomes records. The rooms' entities have their
// names in the room states (SavedRoomNames), which a restore checks against the room files (CheckRestoredRoomNames).
//
//-----------------------------------------------------------------------------

// Reads the length of an entity list and asserts it against the game's (AssertGameContent)
HSaveError ReadListLength(RecordInput &rec, uint32_t game_count, const char *content_name, RestoredData &r_data,
                          uint32_t &record_count, uint32_t &saved_count)
{
    HSaveError err;
    saved_count = ReadLayoutCount(rec);
    if (!rec.Ok())
        return RecordError(rec);
    if (!AssertGameContent(err, saved_count, game_count, content_name, r_data.Result, record_count))
        return err;
    return HSaveError::None();
}

// The script name of object index of a list in a game's definition; empty past the definition's list
using ScriptNameFn = String (*)(const GameDef &game_def, size_t index);

String CharacterScriptName(const GameDef &game_def, size_t index)
{
    return index < game_def.Characters.size() ? game_def.Characters[index].ScriptName : String();
}

String InventoryItemScriptName(const GameDef &game_def, size_t index)
{
    return index < game_def.InventoryItemScriptNames.size() ? game_def.InventoryItemScriptNames[index] : String();
}

String DialogScriptName(const GameDef &game_def, size_t index)
{
    return index < game_def.Dialogs.size() ? game_def.Dialogs[index].ScriptName : String();
}

String MouseCursorScriptName(const GameDef &game_def, size_t index)
{
    return index < game_def.MouseCursors.size() ? game_def.MouseCursors[index].ScriptName : String();
}

// An entity list whose objects a save names: its name in the restore's messages, as the count's message has it, and
// the script name of one of its objects in a definition
struct NamedList
{
    const char *ContentName;
    ScriptNameFn ScriptName;
};

const NamedList kCharacterNames = {"Characters", &CharacterScriptName};
const NamedList kInventoryItemNames = {"Inventory Items", &InventoryItemScriptName};
const NamedList kDialogNames = {"Dialogs", &DialogScriptName};
const NamedList kMouseCursorNames = {"Mouse Cursors", &MouseCursorScriptName};

// Writes the script names of the first count objects of a list as the current game's definition has them: every object
// of the saved list, whether the block writes it or leaves it out
void WriteListNames(RecordOutput &rec, size_t count, const NamedList &list)
{
    const GameDef &game_def = Game::Current().Def();
    for (size_t i = 0; i < count; ++i)
        rec.WriteString(list.ScriptName(game_def, i));
}

// Reads the script names of the saved_count objects of a saved list and checks each one against the current game's
// definition, for the indices that the game's list has too (game_count): the names must be the same, case and all (two
// empty names agree). A difference is an error whatever the restore's flags (kSvgErr_GameContentAssertion), the first
// of the list: "Mismatching <list>: #<index> is "<saved>" in the save and "<game>" in the game." (ScriptNameMismatch).
// Each name is read within what the block holds (RecordInput::ReadString), and nothing is made of saved_count.
HSaveError ReadListNames(RecordInput &rec, uint32_t saved_count, size_t game_count, const NamedList &list)
{
    const GameDef &game_def = Game::Current().Def();
    for (uint32_t i = 0; i < saved_count; ++i)
    {
        const String saved = rec.ReadString();
        if (!rec.Ok())
            return RecordError(rec);
        if (i >= game_count)
            continue;
        const String in_game = list.ScriptName(game_def, i);
        if (saved.Compare(in_game) != 0)
            return ScriptNameMismatch(list.ContentName, i, saved, in_game);
    }
    return HSaveError::None();
}

// Reads what the list of the characters, the inventory items or the mouse cursors holds before its schema: its length,
// asserted against the game's (ReadListLength), then its script names (ReadListNames)
HSaveError ReadListHead(RecordInput &rec, uint32_t game_count, const NamedList &list, RestoredData &r_data,
                        uint32_t &record_count, uint32_t &saved_count)
{
    HSaveError err = ReadListLength(rec, game_count, list.ContentName, r_data, record_count, saved_count);
    if (!err)
        return err;
    return ReadListNames(rec, saved_count, game_count, list);
}

using CharacterRecords = EntityRecords<CharacterDef, CharacterState>;
constexpr auto kCharacterTypes = CharacterRecords::DescribeWith();

void WriteCharactersBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    const int count = game.Def().CharacterCount;
    const std::vector<size_t> written = ObjectsToWrite<CharacterRecords>(game.Characters, static_cast<size_t>(count),
                                                                         BaselineList(context, &Game::Characters));
    RecordOutput rec(out);
    rec.WriteInt(count);
    WriteListNames(rec, static_cast<size_t>(count), kCharacterNames);
    WriteListSchema(schema, out, written.size());
    WriteListObjects(rec, written, [&](size_t i) { CharacterRecords::WriteSet(game.Characters[i], schema, rec); });
}

// What a restored character needs besides its fields, as the legacy reader does it (Character::ReadFromSavegame): the
// fields derived from the view lock computed again, and no more inventory than the engine keeps, which no row says. A
// character that the save does not hold has both from the start (StartGameValues: UpdateEffectiveValues, and the
// inventory list of FillInventoryLists, which stops at MAX_CHAR_INVENTORY).
void FinishRestoredCharacter(Character &ch)
{
    if (ch.Inventory.size() > MAX_CHAR_INVENTORY)
        ch.Inventory.resize(MAX_CHAR_INVENTORY);
    ch.UpdateEffectiveValues();
}

HSaveError ReadCharactersBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                               RestoredData &r_data)
{
    Game &game = Game::Current();
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    HSaveError err = ReadListHead(rec, game.Def().CharacterCount, kCharacterNames, r_data, r_data.DataCounts.Characters,
                                  saved_count);
    if (!err)
        return err;
    if (!schema.Read(in))
        return SchemaError();
    ReadListObjects(
        rec, saved_count, game.Characters.size(),
        [&](size_t i, const RecordType &type) { return CharacterRecords::Read(game.Characters[i], rec, type); },
        [&](size_t i) { FinishRestoredCharacter(game.Characters[i]); });
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError PrescanCharactersBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                                  RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    return ReadListHead(rec, Game::Current().Def().CharacterCount, kCharacterNames, r_data,
                        r_data.DataCounts.Characters, saved_count);
}

using InventoryRecords = EntityRecords<InventoryItemDef, InventoryItemState>;
constexpr auto kInventoryTypes = InventoryRecords::DescribeWith();

void WriteInventoryBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    const int count = game.Def().InventoryItemCount;
    const std::vector<size_t> written = ObjectsToWrite<InventoryRecords>(
        game.InventoryItems, static_cast<size_t>(count), BaselineList(context, &Game::InventoryItems));
    RecordOutput rec(out);
    rec.WriteInt(count);
    WriteListNames(rec, static_cast<size_t>(count), kInventoryItemNames);
    WriteListSchema(schema, out, written.size());
    WriteListObjects(rec, written, [&](size_t i) { InventoryRecords::WriteSet(game.InventoryItems[i], schema, rec); });
}

HSaveError ReadInventoryBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                              RestoredData &r_data)
{
    Game &game = Game::Current();
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    HSaveError err = ReadListHead(rec, game.Def().InventoryItemCount, kInventoryItemNames, r_data,
                                  r_data.DataCounts.InventoryItems, saved_count);
    if (!err)
        return err;
    if (!schema.Read(in))
        return SchemaError();
    ReadListObjects(
        rec, saved_count, game.InventoryItems.size(), [&](size_t i, const RecordType &type)
        { return InventoryRecords::Read(game.InventoryItems[i], rec, type); }, &NoFinish);
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError PrescanInventoryBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                                 RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    return ReadListHead(rec, Game::Current().Def().InventoryItemCount, kInventoryItemNames, r_data,
                        r_data.DataCounts.InventoryItems, saved_count);
}

using DialogRecords = EntityRecords<DialogDef, DialogState>;
constexpr auto kDialogTypes = DialogRecords::DescribeWith();

void WriteDialogsBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    const int count = game.Def().DialogCount;
    // The live dialogs are compared, with their texts as they are, and a copy with blanked texts is written (below). The
    // two agree: an option without DFLG_TEXTSET has the definition's text in the current game and in the baseline alike
    // (Dialog.SetOptionText sets the flag whenever the text differs from the definition's), so its text tells the two
    // dialogs apart only along with the flag; and the reader gives such an option of a written dialog the definition's
    // text (GiveDefinitionTexts), which a dialog left out has from the start.
    const std::vector<size_t> written =
        ObjectsToWrite<DialogRecords>(game.Dialogs, static_cast<size_t>(count), BaselineList(context, &Game::Dialogs));
    RecordOutput rec(out);
    rec.WriteInt(count);
    for (int i = 0; i < count; ++i)
        rec.WriteInt(static_cast<int64_t>(game.Dialogs[i].Options.size()));
    WriteListNames(rec, static_cast<size_t>(count), kDialogNames);
    WriteListSchema(schema, out, written.size());
    WriteListObjects(rec, written,
                     [&](size_t i)
                     {
                         // A save holds an option's text only while a script has changed it (DFLG_TEXTSET,
                         // Dialog.SetOptionText): the others are blanked in the copy written, and the reader gives them
                         // the definition's (GiveDefinitionTexts). A row cannot say "saved under a flag".
                         Dialog dialog = game.Dialogs[i];
                         for (DialogOption &opt : dialog.Options)
                         {
                             if ((opt.Flags & DFLG_TEXTSET) == 0)
                                 opt.Text = String();
                         }
                         DialogRecords::WriteSet(dialog, schema, rec);
                     });
}

// Gives the options of a restored dialog that the save holds and whose text no script changed (no DFLG_TEXTSET) their
// definition's text: the save holds none for them (WriteDialogsBlock). An option that the definition does not have
// gets an empty text, as from the legacy reader. A dialog that the save does not hold has the definition's texts from
// the start (StartFromDefinitions).
void GiveDefinitionTexts(Dialog &dialog, const DialogDef *def, size_t saved_options)
{
    for (size_t o = 0; o < std::min(saved_options, dialog.Options.size()); ++o)
    {
        DialogOption &opt = dialog.Options[o];
        if ((opt.Flags & DFLG_TEXTSET) == 0)
            opt.Text = (def && o < def->Options.size()) ? def->Options[o].Text : String();
    }
}

// Reads what the dialogs' list holds before its schema: its length and the dialogs' option counts, asserted against the
// game's, then the dialogs' script names (ReadListNames)
HSaveError ReadDialogsHead(RecordInput &rec, RestoredData &r_data, uint32_t &saved_count)
{
    Game &game = Game::Current();
    const int game_count = game.Def().DialogCount;
    HSaveError err =
        ReadListLength(rec, game_count, kDialogNames.ContentName, r_data, r_data.DataCounts.Dialogs, saved_count);
    if (!err)
        return err;
    r_data.DataCounts.DialogOptions.clear();
    for (uint32_t i = 0; i < saved_count && rec.Ok(); ++i)
    {
        const uint32_t option_count = ReadLayoutCount(rec);
        r_data.DataCounts.DialogOptions.push_back(option_count);
        if (rec.Ok() && i < game.Dialogs.size() &&
            !AssertGameObjectContent(err, option_count, static_cast<uint32_t>(game.Dialogs[i].Options.size()),
                                     "Options", "Dialog", i, r_data.Result, r_data.DataCounts.DialogOptions.back()))
            return err;
    }
    if (!rec.Ok())
        return RecordError(rec);
    return ReadListNames(rec, saved_count, static_cast<size_t>(game_count), kDialogNames);
}

HSaveError ReadDialogsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/, RestoredData &r_data)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    HSaveError err = ReadDialogsHead(rec, r_data, saved_count);
    if (!err)
        return err;
    if (!schema.Read(in))
        return SchemaError();
    ReadListObjects(
        rec, saved_count, game.Dialogs.size(),
        [&](size_t i, const RecordType &type) { return DialogRecords::Read(game.Dialogs[i], rec, type); },
        [&](size_t i)
        {
            const DialogDef *def = i < game_def.Dialogs.size() ? &game_def.Dialogs[i] : nullptr;
            GiveDefinitionTexts(game.Dialogs[i], def, r_data.DataCounts.DialogOptions[i]);
        });
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError PrescanDialogsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                               RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    return ReadDialogsHead(rec, r_data, saved_count);
}

using MouseCursorRecords = EntityRecords<MouseCursorDef>;
constexpr auto kMouseCursorTypes = MouseCursorRecords::DescribeWith();

void WriteMouseCursorsBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    const int count = game.Def().MouseCursorCount;
    const std::vector<size_t> written = ObjectsToWrite<MouseCursorRecords>(
        game.MouseCursors, static_cast<size_t>(count), BaselineList(context, &Game::MouseCursors));
    RecordOutput rec(out);
    rec.WriteInt(count);
    WriteListNames(rec, static_cast<size_t>(count), kMouseCursorNames);
    WriteListSchema(schema, out, written.size());
    WriteListObjects(rec, written, [&](size_t i) { MouseCursorRecords::WriteSet(game.MouseCursors[i], schema, rec); });
}

HSaveError ReadMouseCursorsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                                 RestoredData &r_data)
{
    Game &game = Game::Current();
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    HSaveError err = ReadListHead(rec, game.Def().MouseCursorCount, kMouseCursorNames, r_data,
                                  r_data.DataCounts.Cursors, saved_count);
    if (!err)
        return err;
    if (!schema.Read(in))
        return SchemaError();
    ReadListObjects(
        rec, saved_count, game.MouseCursors.size(), [&](size_t i, const RecordType &type)
        { return MouseCursorRecords::Read(game.MouseCursors[i], rec, type); }, &NoFinish);
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError PrescanMouseCursorsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                                    RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    return ReadListHead(rec, Game::Current().Def().MouseCursorCount, kMouseCursorNames, r_data,
                        r_data.DataCounts.Cursors, saved_count);
}

using ViewRecords = EntityRecords<ViewDef>;
constexpr auto kViewTypes = ViewRecords::DescribeWith();

void WriteViewsBlock(const RecordSchema &schema, Stream *out, const WriteContext &context)
{
    Game &game = Game::Current();
    const int count = game.Def().ViewCount;
    const std::vector<size_t> written =
        ObjectsToWrite<ViewRecords>(game.Views, static_cast<size_t>(count), BaselineList(context, &Game::Views));
    RecordOutput rec(out);
    rec.WriteInt(count);
    for (int view = 0; view < count; ++view)
    {
        rec.WriteInt(game.Views[view].LoopCount);
        for (int loop = 0; loop < game.Views[view].LoopCount; ++loop)
            rec.WriteInt(game.Views[view].Loops[loop].FrameCount);
    }
    WriteListSchema(schema, out, written.size());
    WriteListObjects(rec, written, [&](size_t i) { ViewRecords::WriteSet(game.Views[i], schema, rec); });
}

// Reads the views' length and their loops' and frames' counts, asserting them against the game's
HSaveError ReadViewCounts(RecordInput &rec, RestoredData &r_data, uint32_t &saved_count)
{
    Game &game = Game::Current();
    HSaveError err = ReadListLength(rec, game.Def().ViewCount, "Views", r_data, r_data.DataCounts.Views, saved_count);
    if (!err)
        return err;
    r_data.DataCounts.ViewLoops.clear();
    r_data.DataCounts.ViewFrames.clear();
    for (uint32_t view = 0; view < saved_count && rec.Ok(); ++view)
    {
        const uint32_t loop_count = ReadLayoutCount(rec);
        r_data.DataCounts.ViewLoops.push_back(loop_count);
        r_data.DataCounts.ViewFrames.push_back(0u);
        const bool has_view = view < game.Views.size();
        if (rec.Ok() && has_view &&
            !AssertGameObjectContent(err, loop_count, static_cast<uint32_t>(game.Views[view].LoopCount), "Loops",
                                     "View", view, r_data.Result, r_data.DataCounts.ViewLoops.back()))
            return err;
        for (uint32_t loop = 0; loop < loop_count && rec.Ok(); ++loop)
        {
            const uint32_t frame_count = ReadLayoutCount(rec);
            if (rec.Ok() && has_view && loop < static_cast<uint32_t>(game.Views[view].LoopCount) &&
                !AssertGameObjectContent2(err, frame_count,
                                          static_cast<uint32_t>(game.Views[view].Loops[loop].FrameCount), "Frame",
                                          "View", view, "Loop", loop, r_data.Result, r_data.DataCounts.Dummy))
                return err;
            r_data.DataCounts.ViewFrames.back() += frame_count;
        }
    }
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError ReadViewsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/, RestoredData &r_data)
{
    Game &game = Game::Current();
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    HSaveError err = ReadViewCounts(rec, r_data, saved_count);
    if (!err)
        return err;
    if (!schema.Read(in))
        return SchemaError();
    ReadListObjects(
        rec, saved_count, game.Views.size(),
        [&](size_t i, const RecordType &type) { return ViewRecords::Read(game.Views[i], rec, type); }, &NoFinish);
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

HSaveError PrescanViewsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                             RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    uint32_t saved_count = 0;
    return ReadViewCounts(rec, r_data, saved_count);
}

//-----------------------------------------------------------------------------
//
// The lists that grow during play: "Overlays", "AnimatedOverlays", "Room States", "Loaded Room State", "Move Lists". A
// new game has none of their objects, so every object that exists is written whole: no baseline.
//
//-----------------------------------------------------------------------------

// The largest number of slots that a reader makes for a saved number that no count of the block bounds: a move list's
// index and the length of the list of move lists, an overlay's ID (an empty slot takes no byte of the block); well above
// what a game has at a time, since the slots that the game freed are taken again
const int64_t kMaxSavedSlots = 65536;

// Fails the read of a saved slot number outside 0 to kMaxSavedSlots - 1
bool CheckSlotNumber(RecordInput &rec, int64_t number, const char *what)
{
    if (rec.Ok() && (number < 0 || number >= kMaxSavedSlots))
        rec.Fail(String::FromFormat("%s of %lld (the largest taken: %lld)", what, static_cast<long long>(number),
                                    static_cast<long long>(kMaxSavedSlots - 1)));
    return rec.Ok();
}

const DescribeFn kOverlayTypes[] = {&Describe<ScreenOverlayState>};

void WriteOverlaysBlock(const RecordSchema &schema, Stream *out, const WriteContext & /*context*/)
{
    const auto &overlays = get_overlays();
    RecordOutput rec(out);
    const size_t count = static_cast<size_t>(
        std::count_if(overlays.begin(), overlays.end(), [](const ScreenOverlay &over) { return over.GetID() >= 0; }));
    WriteListSchema(schema, out, count);
    rec.WriteCount(count);
    for (const ScreenOverlay &over : overlays)
    {
        if (over.GetID() < 0)
            continue;
        rec.WriteCount(1);
        WriteSetRecord(over.GetState(), schema, rec);
    }
}

// Builds the overlays' list as the legacy reader does (ReadOverlays): each overlay at its ID, with the slots between
// them free; an overlay with an ID below 0 is left out
HSaveError ReadOverlaysBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                             RestoredData & /*r_data*/)
{
    RecordSchema schema;
    if (!schema.Read(in))
        return SchemaError();
    RecordInput rec(in, schema);
    std::vector<ScreenOverlay> overs;
    std::vector<bool> used_ids;
    const uint64_t count = rec.ReadCount();
    for (uint64_t i = 0; i < count && rec.Ok(); ++i)
    {
        ScreenOverlayState state;
        ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(state, rec, type); });
        if (!rec.Ok() || state.ID < 0 || !CheckSlotNumber(rec, state.ID, "an overlay ID"))
            continue;
        const size_t id = static_cast<size_t>(state.ID);
        if (id >= overs.size())
        {
            overs.resize(id + 1);
            used_ids.resize(id + 1);
        }
        overs[id] = ScreenOverlay(state);
        used_ids[id] = true;
    }
    if (!rec.Ok())
        return RecordError(rec);
    get_overlays().Set(std::move(overs), used_ids);
    return HSaveError::None();
}

const DescribeFn kAnimatedOverlayTypes[] = {&Describe<AnimatedOverlayState>};

void WriteAnimatedOverlaysBlock(const RecordSchema &schema, Stream *out, const WriteContext & /*context*/)
{
    const std::vector<AnimatedOverlay> &animations = GetAnimatedOverlays();
    RecordOutput rec(out);
    const size_t count = static_cast<size_t>(std::count_if(
        animations.begin(), animations.end(), [](const AnimatedOverlay &anim) { return anim.GetOverID() >= 0; }));
    WriteListSchema(schema, out, count);
    rec.WriteCount(count);
    for (const AnimatedOverlay &anim : animations)
    {
        if (anim.GetOverID() < 0)
            continue;
        rec.WriteCount(1);
        WriteSetRecord(anim.GetState(), schema, rec);
    }
}

// Adds each animation as the legacy reader does (ReadAnimOverlays, AddAnimatedOverlay); one of an overlay ID below 0 is
// left out
HSaveError ReadAnimatedOverlaysBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                                     RestoredData & /*r_data*/)
{
    RecordSchema schema;
    if (!schema.Read(in))
        return SchemaError();
    RecordInput rec(in, schema);
    const uint64_t count = rec.ReadCount();
    for (uint64_t i = 0; i < count && rec.Ok(); ++i)
    {
        AnimatedOverlayState state;
        ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(state, rec, type); });
        if (!rec.Ok() || state.OverlayID < 0 || !CheckSlotNumber(rec, state.OverlayID, "an animation's overlay ID"))
            continue;
        AddAnimatedOverlay(AnimatedOverlay(state));
    }
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

// Writes a room state as "Room States" and "Loaded Room State" hold it: the count of its objects, then its record set
// {RoomEntityNames, RoomState}
void WriteRoomState(const RoomState &state, const RecordSchema &schema, RecordOutput &rec)
{
    rec.WriteCount(state.Objects.size());
    rec.WriteCount(2);
    WriteSetRecord(RoomNamesOf(state), schema, rec);
    WriteSetRecord(state, schema, rec);
}

// What a restored room object needs besides its fields, as the legacy reader does it (RoomObject::ReadFromSavegame):
// its ID, which is its index until the room's load gives the definition's; the sprite's size, derived from the saved
// one; the graphic space computed from them
void FinishRestoredRoomObject(RoomObject &obj, size_t index)
{
    obj.ID = static_cast<int>(index);
    obj.SpriteWidth = obj.Width;
    obj.SpriteHeight = obj.Height;
    obj.UpdateGraphicSpace();
}

// Reads a room state that WriteRoomState wrote into a new state: the object list is made of the saved length before
// the record is read, as a list of records keeps its length when it is read, and no longer than a room has (the room
// file's limit); the entities take the saved script names (a names record sets r_data.HasRoomNames)
void ReadRoomState(RecordInput &rec, RoomState &state, RestoredData &r_data)
{
    state = RoomState();
    const uint64_t object_count = rec.ReadCount();
    if (rec.Ok() && object_count > MAX_ROOM_OBJECTS)
        rec.Fail(String::FromFormat("a room state of %llu objects (the largest a room has: %d)",
                                    static_cast<unsigned long long>(object_count), MAX_ROOM_OBJECTS));
    if (!rec.Ok())
        return;
    state.Objects.resize(static_cast<size_t>(object_count));
    SavedRoomNames names;
    bool has_names = false;
    ReadRecordSet(rec,
                  [&](const RecordType &type)
                  {
                      if (ReadIfType(names, rec, type))
                      {
                          has_names = true;
                          return true;
                      }
                      return ReadIfType(state, rec, type);
                  });
    if (!rec.Ok())
        return;
    for (size_t i = 0; i < state.Objects.size(); ++i)
        FinishRestoredRoomObject(state.Objects[i], i);
    if (has_names)
    {
        GiveRoomNames(names, state);
        r_data.HasRoomNames = true;
    }
}

const DescribeFn kRoomStatesTypes[] = {&Describe<SavedRoomNames>, &Describe<RoomState>};

void WriteRoomStatesBlock(const RecordSchema &schema, Stream *out, const WriteContext & /*context*/)
{
    // the rooms the player has been in
    std::vector<int> visited;
    for (int i = 0; i < MAX_ROOMS; ++i)
    {
        const RoomState *state = GetRoomStateIfExists(i);
        if (state && state->IsVisited)
            visited.push_back(i);
    }
    RecordOutput rec(out);
    WriteListSchema(schema, out, visited.size());
    rec.WriteCount(visited.size());
    for (int i : visited)
    {
        rec.WriteInt(i);
        WriteRoomState(*GetRoomStateIfExists(i), schema, rec);
    }
}

// Each state goes to its room number, as the legacy reader takes it (ReadRoomStates), and starts as a new state
// whatever the game held for that room
HSaveError ReadRoomStatesBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                               RestoredData &r_data)
{
    RecordSchema schema;
    if (!schema.Read(in))
        return SchemaError();
    RecordInput rec(in, schema);
    const uint64_t count = rec.ReadCount();
    for (uint64_t i = 0; i < count && rec.Ok(); ++i)
    {
        const int64_t id = rec.ReadInt();
        if (!rec.Ok())
            break;
        if (id < 0 || id >= MAX_ROOMS)
            return new SavegameError(kSvgErr_IncompatibleEngine,
                                     "Restore game error: incompatible room index (id: %lld, range: 0 - %d).",
                                     static_cast<long long>(id), MAX_ROOMS - 1);
        rec.EnterItem(static_cast<size_t>(id));
        ReadRoomState(rec, *GetRoomState(static_cast<int>(id)), r_data);
        rec.Leave();
    }
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

const DescribeFn kLoadedRoomTypes[] = {&Describe<SavedLoadedRoomAreas>, &Describe<SavedRoomNames>,
                                       &Describe<RoomState>};

// Writes the images of the loaded room that the game changed, of a list of count: the count, then each image as a flag,
// 1 if it is changed, and the bitmap if it is
template <typename ImageFn>
void WriteChangedImages(RecordOutput &rec, Stream *out, size_t count, const std::vector<bool> &changed, ImageFn image)
{
    rec.WriteCount(count);
    for (size_t i = 0; i < count; ++i)
    {
        const bool is_changed = i < changed.size() && changed[i];
        rec.WriteInt(is_changed ? 1 : 0);
        if (is_changed)
            WriteBitmap(image(i), out, false /* not compressed: the block is */);
    }
}

void WriteLoadedRoomBlock(const RecordSchema &schema, Stream *out, const WriteContext & /*context*/)
{
    const Game &game = Game::Current();
    const Room &room = Room::Current();
    RecordOutput rec(out);
    rec.WriteInt(game.DisplayedRoom);
    if (game.DisplayedRoom < 0)
        return;
    // a room with a state of its own: the schema of the areas' record alone, the temporary state's types unused (the
    // reader reads any schema)
    const bool holds_temp_state = game.DisplayedRoom >= MAX_ROOMS;
    RecordSchema areas_schema;
    if (!holds_temp_state)
        Describe<SavedLoadedRoomAreas>(areas_schema);
    const RecordSchema &written_schema = holds_temp_state ? schema : areas_schema;
    written_schema.Write(out);
    WriteChangedImages(rec, out, room.BgImages.size(), room.BgModified,
                       [&room](size_t i) { return room.BgImages[i].get(); });
    const std::vector<bool> masks_changed(std::begin(room.MaskModified), std::end(room.MaskModified));
    WriteChangedImages(rec, out, kNumRoomAreaTypes, masks_changed,
                       [&room](size_t i) { return room.GetMask(static_cast<RoomAreaMask>(i)); });
    SavedLoadedRoomAreas areas;
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        areas.RegionLights[i] = room.Regions[i].Light;
        areas.RegionTints[i] = room.Regions[i].Tint;
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        areas.WalkAreaScalingFar[i] = room.WalkAreas[i].ScalingFar;
        areas.WalkAreaScalingNear[i] = room.WalkAreas[i].ScalingNear;
    }
    rec.WriteCount(1);
    WriteSetRecord(areas, written_schema, rec);
    // a room without a state of its own keeps its state in the temporary one
    if (holds_temp_state)
        WriteRoomState(room.TempState, schema, rec);
}

// Reads a bitmap that WriteBitmap wrote, not compressed, within what the block holds: the size that its header states is
// checked against what the stream has left before the bitmap is made (ReadBitmap makes it of the size it reads). Null,
// with the read failed, if it does not fit or cannot be made.
std::unique_ptr<Bitmap> ReadBlockBitmap(Stream *in, RecordInput &rec)
{
    const soff_t header_pos = in->GetPosition();
    const soff_t header_size = 3 * sizeof(int32_t);
    if (in->GetLength() - header_pos < header_size)
    {
        rec.Fail("a bitmap past the block's end");
        return nullptr;
    }
    const int32_t width = in->ReadInt32();
    const int32_t height = in->ReadInt32();
    const int32_t color_depth = in->ReadInt32();
    const bool known_depth =
        color_depth == 8 || color_depth == 15 || color_depth == 16 || color_depth == 24 || color_depth == 32;
    const int64_t pixel_size =
        static_cast<int64_t>(width) * static_cast<int64_t>(height) * ((static_cast<int64_t>(color_depth) + 7) / 8);
    if (width <= 0 || height <= 0 || !known_depth || pixel_size > in->GetLength() - in->GetPosition())
    {
        rec.Fail(String::FromFormat("a bitmap of %dx%dx%d, %jd bytes left", width, height, color_depth,
                                    static_cast<intmax_t>(in->GetLength() - in->GetPosition())));
        return nullptr;
    }
    in->Seek(header_pos, kSeekBegin);
    std::unique_ptr<Bitmap> bitmap(ReadBitmap(in, false /* not compressed: the block is */));
    if (!bitmap)
        rec.Fail(String::FromFormat("a bitmap of %dx%dx%d that cannot be made", width, height, color_depth));
    return bitmap;
}

// Reads the images that WriteChangedImages wrote: give(index, bitmap) takes each changed one; a list longer than
// max_count is an error
template <typename GiveFn>
void ReadChangedImages(RecordInput &rec, Stream *in, size_t max_count, GiveFn give)
{
    const uint64_t count = rec.ReadCount();
    if (rec.Ok() && count > max_count)
        rec.Fail(String::FromFormat("a list of %llu images (the largest taken: %zu)",
                                    static_cast<unsigned long long>(count), max_count));
    for (uint64_t i = 0; i < count && rec.Ok(); ++i)
    {
        if (rec.ReadInt() == 0 || !rec.Ok())
            continue;
        std::unique_ptr<Bitmap> bitmap = ReadBlockBitmap(in, rec);
        if (bitmap)
            give(static_cast<size_t>(i), std::move(bitmap));
    }
}

// Gives RestoredData what the legacy reader gives it (ReadThisRoom): the room number, the changed images, the regions'
// and walkable areas' values; the temporary room's state goes to the room (Room::TempState), as a new state
HSaveError ReadLoadedRoomBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                               RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    const int64_t room_number = rec.ReadInt();
    if (rec.Ok() && (room_number < INT32_MIN || room_number > INT32_MAX))
        rec.Fail(String::FromFormat("a room number of %lld", static_cast<long long>(room_number)));
    if (!rec.Ok())
        return RecordError(rec);
    r_data.Room = static_cast<int>(room_number);
    r_data.DataCounts.Room = r_data.Room;
    if (r_data.Room < 0)
        return HSaveError::None();
    if (!schema.Read(in))
        return SchemaError();
    // the backgrounds: as many as the saved room had, no more than a room has (MAX_ROOM_BGFRAMES); the list made as long
    // as the last changed one needs
    ReadChangedImages(rec, in, MAX_ROOM_BGFRAMES,
                      [&r_data](size_t i, std::unique_ptr<Bitmap> bitmap)
                      {
                          if (i >= r_data.RoomBkgScene.size())
                              r_data.RoomBkgScene.resize(i + 1);
                          r_data.RoomBkgScene[i] = std::move(bitmap);
                      });
    ReadChangedImages(rec, in, kNumRoomAreaTypes,
                      [&r_data](size_t i, std::unique_ptr<Bitmap> bitmap) { r_data.RoomMask[i] = std::move(bitmap); });
    SavedLoadedRoomAreas areas;
    ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(areas, rec, type); });
    if (!rec.Ok())
        return RecordError(rec);
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        r_data.RoomLightLevels[i] = static_cast<short>(areas.RegionLights[i]);
        r_data.RoomTintLevels[i] = areas.RegionTints[i];
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        r_data.RoomZoomLevels1[i] = static_cast<short>(areas.WalkAreaScalingFar[i]);
        r_data.RoomZoomLevels2[i] = static_cast<short>(areas.WalkAreaScalingNear[i]);
    }
    if (r_data.Room >= MAX_ROOMS)
        ReadRoomState(rec, Room::Current().TempState, r_data);
    return rec.Ok() ? HSaveError::None() : RecordError(rec);
}

// The room the save was made in, which a script reads from RestoredSaveInfo
HSaveError PrescanLoadedRoomBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                                  RestoredData &r_data)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    const int64_t room_number = rec.ReadInt();
    if (!rec.Ok())
        return RecordError(rec);
    r_data.DataCounts.Room = static_cast<int>(room_number);
    return HSaveError::None();
}

const DescribeFn kMoveListTypes[] = {&Describe<MoveList>};

void WriteMoveListsBlock(const RecordSchema &schema, Stream *out, const WriteContext & /*context*/)
{
    const std::vector<MoveList> &lists = Game::Current().MoveLists.Lists;
    std::vector<size_t> written;
    for (size_t i = 0; i < lists.size(); ++i)
    {
        if (!lists[i].IsEmpty())
            written.push_back(i);
    }
    RecordOutput rec(out);
    rec.WriteInt(static_cast<int64_t>(lists.size()));
    WriteListSchema(schema, out, written.size());
    WriteListObjects(rec, written,
                     [&](size_t i)
                     {
                         rec.WriteCount(1);
                         WriteSetRecord(lists[i], schema, rec);
                     });
}

// Leaves the game's move lists as the legacy reader does for the same content (ReadMoveLists): the list of the saved
// length, each list at its index (MoveState::kNoMoveList is no list's) and the others empty; then the empty slots
// above kNoMoveList are the free ones that add_movelist takes again, in the order of their indices (restore_movelists)
HSaveError ReadMoveListsBlock(Stream *in, SaveRevision /*revision*/, const PreservedParams & /*pp*/,
                              RestoredData & /*r_data*/)
{
    RecordSchema schema;
    RecordInput rec(in, schema);
    const int64_t length = rec.ReadInt();
    if (!CheckSlotNumber(rec, length, "a list of move lists of a length"))
        return RecordError(rec);
    if (!schema.Read(in))
        return SchemaError();
    std::vector<MoveList> lists(static_cast<size_t>(length));
    const uint64_t count = rec.ReadCount();
    for (uint64_t i = 0; i < count && rec.Ok(); ++i)
    {
        const int64_t index = rec.ReadInt();
        if (rec.Ok() && (index <= MoveState::kNoMoveList || index >= length))
            rec.Fail(String::FromFormat("a move list #%lld of a list of %lld", static_cast<long long>(index),
                                        static_cast<long long>(length)));
        if (!rec.Ok())
            break;
        MoveList &list = lists[static_cast<size_t>(index)];
        list = MoveList();
        rec.EnterItem(static_cast<size_t>(index));
        ReadRecordSet(rec, [&](const RecordType &type) { return ReadIfType(list, rec, type); });
        rec.Leave();
        list.ComputeCurrentPos();
    }
    if (!rec.Ok())
        return RecordError(rec);
    Game::Current().MoveLists.Lists = std::move(lists);
    restore_movelists();
    return HSaveError::None();
}

//-----------------------------------------------------------------------------
//
// The table of blocks and the framing
//
//-----------------------------------------------------------------------------

using BlockReadFn = HSaveError (*)(Stream *in, SaveRevision revision, const PreservedParams &pp, RestoredData &r_data);

// A block of the save: a block of records, which has record types and a writer and reader of its own, or a carried one,
// which has neither (SavegameComponents::FindCarriedComponent)
struct BlockHandler
{
    const char *Name;
    SaveCmpSelection Selection; // the flags that select it
    // A block of records: the functions that add its record types to its schema, in order (none for a carried block)
    const DescribeFn *Types;
    size_t TypeCount;
    // Whether it holds an entity list, whose objects equal to the baseline's the writer leaves out (EntityRecords)
    bool HoldsEntityList;
    // Writes the block's data: its schema (given, as Types describe it) at its place in the layout, and its values
    void (*Write)(const RecordSchema &schema, Stream *out, const WriteContext &context);
    // Read the block's data, which the stream holds whole (a VectorStream); Prescan is null for a block that a prescan
    // reads past
    BlockReadFn Read;
    BlockReadFn Prescan;
};

// The blocks, in the order a save holds them, which their readers depend on: the managed objects after the entities
// they point to, the scripts' data before them, the move lists after the characters and the room. The names, the order
// and the selection flags are the legacy components'.
const BlockHandler kBlocks[] = {
    {"Game Info", kSaveCmp_GameState, kGameInfoTypes, std::size(kGameInfoTypes), false, WriteGameInfoBlock,
     ReadGameInfoBlock, ReadGameInfoBlock},
    {"Game State", kSaveCmp_GameState, kGameStateTypes, std::size(kGameStateTypes), false, WriteGameStateBlock,
     ReadGameStateBlock, nullptr},
    {"Audio", kSaveCmp_Audio, kAudioTypes.data(), kAudioTypes.size(), true, WriteAudioBlock, ReadAudioBlock,
     PrescanAudioBlock},
    {"Characters", kSaveCmp_Characters, kCharacterTypes.data(), kCharacterTypes.size(), true, WriteCharactersBlock,
     ReadCharactersBlock, PrescanCharactersBlock},
    {"Dialogs", kSaveCmp_Dialogs, kDialogTypes.data(), kDialogTypes.size(), true, WriteDialogsBlock, ReadDialogsBlock,
     PrescanDialogsBlock},
    {"GUI", kSaveCmp_GUI, nullptr, 0, false, nullptr, nullptr, nullptr},
    {"Inventory Items", kSaveCmp_InvItems, kInventoryTypes.data(), kInventoryTypes.size(), true, WriteInventoryBlock,
     ReadInventoryBlock, PrescanInventoryBlock},
    {"Mouse Cursors", kSaveCmp_Cursors, kMouseCursorTypes.data(), kMouseCursorTypes.size(), true,
     WriteMouseCursorsBlock, ReadMouseCursorsBlock, PrescanMouseCursorsBlock},
    {"Views", kSaveCmp_Views, kViewTypes.data(), kViewTypes.size(), true, WriteViewsBlock, ReadViewsBlock,
     PrescanViewsBlock},
    {"Dynamic Sprites", kSaveCmp_DynamicSprites, nullptr, 0, false, nullptr, nullptr, nullptr},
    // the alternate "Dynamic Sprites", which holds only the sprites that objects own, for a selection without them
    {"Dynamic Sprites", kSaveCmp_ObjectSprites, nullptr, 0, false, nullptr, nullptr, nullptr},
    {"Overlays", kSaveCmp_Overlays, kOverlayTypes, std::size(kOverlayTypes), false, WriteOverlaysBlock,
     ReadOverlaysBlock, nullptr},
    {"AnimatedOverlays", kSaveCmp_Overlays, kAnimatedOverlayTypes, std::size(kAnimatedOverlayTypes), false,
     WriteAnimatedOverlaysBlock, ReadAnimatedOverlaysBlock, nullptr},
    // shares its flag with "Dynamic Sprites"
    {"Dynamic Surfaces", kSaveCmp_DynamicSprites, nullptr, 0, false, nullptr, nullptr, nullptr},
    {"Script Modules", kSaveCmp_Scripts, nullptr, 0, false, nullptr, nullptr, nullptr},
    {"Room States", kSaveCmp_Rooms, kRoomStatesTypes, std::size(kRoomStatesTypes), false, WriteRoomStatesBlock,
     ReadRoomStatesBlock, nullptr},
    {"Loaded Room State", kSaveCmp_ThisRoom, kLoadedRoomTypes, std::size(kLoadedRoomTypes), false, WriteLoadedRoomBlock,
     ReadLoadedRoomBlock, PrescanLoadedRoomBlock},
    // goes along with the characters and the room objects
    {"Move Lists", static_cast<SaveCmpSelection>(kSaveCmp_Characters | kSaveCmp_ThisRoom), kMoveListTypes,
     std::size(kMoveListTypes), false, WriteMoveListsBlock, ReadMoveListsBlock, nullptr},
    // the managed objects and their types go along with the scripts
    {"Managed Pool", kSaveCmp_Scripts, nullptr, 0, false, nullptr, nullptr, nullptr},
    {"RTTI", kSaveCmp_Scripts, nullptr, 0, false, nullptr, nullptr, nullptr},
    {"Plugin Data", kSaveCmp_Plugins, nullptr, 0, false, nullptr, nullptr, nullptr},
};

// The tag around the list of blocks
const char *const kBlockListTag = "Blocks";
// The size of a block's header that this engine writes: the header's size, the flags, the data's size, its size
// inflated, as int32
const uint32_t kBlockHeaderSize = 4 * sizeof(int32_t);
// The flags of a block
enum BlockFlags
{
    kBlock_Deflate = 0x0001 // the data is deflated
};
// The largest ratio of inflated to deflated size that deflate gives (about 1032 to 1): a header that says more is not
// believed, before a buffer of that size is made
const uint64_t kMaxDeflateRatio = 1032;

void DescribeBlock(const BlockHandler &handler, RecordSchema &schema)
{
    for (size_t i = 0; i < handler.TypeCount; ++i)
        handler.Types[i](schema);
}

HSaveError WriteBlockData(Stream *out, const BlockHandler &handler, const WriteContext &context)
{
    if (handler.TypeCount > 0)
    {
        RecordSchema schema;
        DescribeBlock(handler, schema);
        handler.Write(schema, out, context);
        return HSaveError::None();
    }
    const SavegameComponents::CarriedComponent carried =
        SavegameComponents::FindCarriedComponent(handler.Name, handler.Selection);
    if (!carried.Write)
        return new SavegameError(kSvgErr_InternalError, "The carried block %s has no writer.", handler.Name);
    return carried.Write(out);
}

HSaveError WriteBlock(Stream *out, const BlockHandler &handler, bool compress, const WriteContext &context)
{
    WriteFormatTag(out, handler.Name, true);
    const soff_t header_pos = out->GetPosition();
    out->WriteInt32(kBlockHeaderSize);
    out->WriteInt32(compress ? kBlock_Deflate : 0);
    out->WriteInt32(0); // the data's size, written below
    out->WriteInt32(0); // its size inflated
    const soff_t data_begin_pos = out->GetPosition();

    HSaveError err;
    uint32_t uncomp_data_sz = 0u;
    if (compress)
    {
        auto deflate_s = std::make_unique<DeflateStream>(out->ReleaseStreamBase(), kStream_Write);
        auto deflate_out = std::make_unique<Stream>(std::move(deflate_s));
        err = WriteBlockData(deflate_out.get(), handler, context);
        // the stream's base goes back to the caller's stream, whatever the write gave
        deflate_s.reset(dynamic_cast<DeflateStream *>(deflate_out->ReleaseStreamBase().release()));
        deflate_s->Finalize();
        uncomp_data_sz = static_cast<uint32_t>(deflate_s->GetProcessedInput());
        out->AttachStreamBase(deflate_s->ReleaseStreamBase());
    }
    else
    {
        err = WriteBlockData(out, handler, context);
    }
    if (!err)
        return err;

    const soff_t data_end_pos = out->GetPosition();
    const uint32_t data_size = static_cast<uint32_t>(data_end_pos - data_begin_pos);
    out->Seek(header_pos + 2 * sizeof(int32_t), kSeekBegin);
    out->WriteInt32(data_size);
    out->WriteInt32(compress ? uncomp_data_sz : data_size);
    out->Seek(data_end_pos, kSeekBegin);
    WriteFormatTag(out, handler.Name, false);
    return HSaveError::None();
}

// What a block's header says of it
struct BlockInfo
{
    String Name;
    soff_t TagOffset = 0;
    uint32_t HeaderSize = 0u;
    uint32_t Flags = 0u; // BlockFlags
    soff_t DataOffset = 0;
    uint32_t DataSize = 0u;
    uint32_t UncompressedDataSize = 0u;
};

// Reads a block of records: its data whole into memory, given to read as a VectorStream; the data that read leaves is an
// error, but for a prescan, which reads what it needs
HSaveError ReadRecordsBlock(Stream *in, const BlockInfo &info, BlockReadFn read, bool prescan, SaveRevision revision,
                            const PreservedParams &pp, RestoredData &r_data)
{
    return ReadFramedData(
        in, info.DataOffset, info.DataSize, info.UncompressedDataSize, (info.Flags & kBlock_Deflate) != 0, false,
        [&](Stream *data, soff_t size) -> HSaveError
        {
            std::vector<uint8_t> bytes(static_cast<size_t>(size));
            if (!bytes.empty() && data->Read(bytes.data(), bytes.size()) != bytes.size())
                return new SavegameError(kSvgErr_InconsistentData, "The block's data end early.");
            Stream block(std::make_unique<VectorStream>(bytes));
            HSaveError err = read(&block, revision, pp, r_data);
            if (err && !prescan && block.GetPosition() != block.GetLength())
                err = new SavegameError(kSvgErr_InconsistentData, "%jd bytes of the block's data were not read.",
                                        static_cast<intmax_t>(block.GetLength() - block.GetPosition()));
            return err;
        });
}

HSaveError ReadBlock(Stream *in, SaveRevision revision, SaveCmpSelection select_cmp, const PreservedParams &pp,
                     RestoredData &r_data, BlockInfo &info)
{
    info = BlockInfo();
    info.TagOffset = in->GetPosition();
    if (!ReadFormatTag(in, info.Name, true))
        return new SavegameError(kSvgErr_ComponentOpeningTagFormat);
    const soff_t header_pos = in->GetPosition();
    info.HeaderSize = in->ReadInt32();
    info.Flags = in->ReadInt32();
    info.DataSize = in->ReadInt32();
    info.UncompressedDataSize = in->ReadInt32();
    if (info.HeaderSize < kBlockHeaderSize)
        return new SavegameError(kSvgErr_InconsistentFormat, "A block's header of %u bytes.", info.HeaderSize);
    in->Seek(header_pos + info.HeaderSize, kSeekBegin);
    info.DataOffset = in->GetPosition();
    // the sizes are checked against what the stream holds before anything is made of that size
    const soff_t left = in->GetLength() - info.DataOffset;
    const bool deflated = (info.Flags & kBlock_Deflate) != 0;
    if (static_cast<soff_t>(info.DataSize) > left ||
        (deflated && info.UncompressedDataSize > static_cast<uint64_t>(info.DataSize) * kMaxDeflateRatio + 64u))
        return new SavegameError(kSvgErr_ComponentSizeMismatch,
                                 "The block's data are %u bytes (%u inflated), %jd left.", info.DataSize,
                                 info.UncompressedDataSize, static_cast<intmax_t>(left));

    // The first block of the name that the selection takes; a name that no block has is an error
    const BlockHandler *handler = nullptr;
    bool known = false;
    for (const BlockHandler &candidate : kBlocks)
    {
        if (info.Name.Compare(candidate.Name) != 0)
            continue;
        known = true;
        if (!handler && (candidate.Selection & select_cmp) != 0)
            handler = &candidate;
    }
    if (!known)
        return new SavegameError(kSvgErr_UnsupportedComponent, "Unknown block: %s.", info.Name.GetCStr());

    const bool prescan = (r_data.Result.RestoreFlags & kSaveRestore_Prescan) != 0;
    HSaveError err;
    const bool holds_records = handler && handler->TypeCount > 0;
    const BlockReadFn read_records = holds_records ? (prescan ? handler->Prescan : handler->Read) : nullptr;
    // a carried block: the legacy component's bytes
    const SavegameComponents::CarriedComponent carried =
        handler && !holds_records ? SavegameComponents::FindCarriedComponent(handler->Name, handler->Selection)
                                  : SavegameComponents::CarriedComponent();
    const auto read_carried = prescan ? carried.Prescan : carried.Read;
    if (read_records)
    {
        err = ReadRecordsBlock(in, info, read_records, prescan, revision, pp, r_data);
    }
    else if (read_carried)
    {
        err = ReadFramedData(in, info.DataOffset, info.DataSize, info.UncompressedDataSize, deflated, prescan,
                             [&](Stream *data, soff_t size)
                             { return read_carried(data, carried.Version, size, pp, r_data); });
    }
    else
    {
        // a block that the selection leaves out, or one that a prescan does not read
        in->Seek(info.DataOffset + info.DataSize, kSeekBegin);
    }
    if (!err)
        return err;
    if (!AssertFormatTag(in, info.Name, false))
        return new SavegameError(kSvgErr_ComponentClosingTagFormat);
    return HSaveError::None();
}

HSaveError ReadAllImpl(Stream *in, SaveRevision revision, SaveCmpSelection select_cmp, const PreservedParams &pp,
                       RestoredData &r_data)
{
    if (!AssertFormatTag(in, kBlockListTag, true))
        return new SavegameError(kSvgErr_ComponentListOpeningTagFormat);
    for (size_t idx = 0;; ++idx)
    {
        // the list's closing tag is the only way the list ends well
        const soff_t off = in->GetPosition();
        if (AssertFormatTag(in, kBlockListTag, false))
            return HSaveError::None();
        in->Seek(off, kSeekBegin);
        if (in->EOS())
            return new SavegameError(kSvgErr_ComponentListClosingTagMissing);

        BlockInfo info;
        HSaveError err = ReadBlock(in, revision, select_cmp, pp, r_data, info);
        if (!err)
        {
            return new SavegameError(err, kSvgErr_ComponentUnserialization, "(#%zu) %s, at offset %jd.", idx,
                                     info.Name.IsEmpty() ? "unknown" : info.Name.GetCStr(),
                                     static_cast<intmax_t>(info.TagOffset));
        }
    }
}

} // namespace

namespace SavegameBlocks
{

HSaveError WriteAll(Stream *out, SaveCmpSelection select_cmp, bool compress, uint32_t loop_counter,
                    const Game *baseline)
{
    WriteContext context;
    context.LoopCounter = loop_counter;
    context.Baseline = baseline;
    WriteFormatTag(out, kBlockListTag, true);
    for (size_t i = 0; i < std::size(kBlocks); ++i)
    {
        if ((kBlocks[i].Selection & select_cmp) == 0)
            continue;
        HSaveError err = WriteBlock(out, kBlocks[i], compress, context);
        if (!err)
            return new SavegameError(err, kSvgErr_ComponentSerialization, "Block: (#%zu) %s", i, kBlocks[i].Name);
    }
    WriteFormatTag(out, kBlockListTag, false);
    return HSaveError::None();
}

bool HoldsEntityLists(SaveCmpSelection select_cmp)
{
    return std::any_of(std::begin(kBlocks), std::end(kBlocks), [select_cmp](const BlockHandler &handler)
                       { return handler.HoldsEntityList && (handler.Selection & select_cmp) != 0; });
}

HSaveError ReadAll(Stream *in, SaveRevision revision, SaveCmpSelection select_cmp, const PreservedParams &pp,
                   RestoredData &r_data)
{
    return ReadAllImpl(in, revision, select_cmp, pp, r_data);
}

HSaveError PrescanAll(Stream *in, SaveRevision revision, SaveCmpSelection select_cmp, const PreservedParams &pp,
                      RestoredData &r_data)
{
    r_data.Result.RestoreFlags = (SaveRestorationFlags)(r_data.Result.RestoreFlags | kSaveRestore_Prescan);
    return ReadAllImpl(in, revision, select_cmp, pp, r_data);
}

std::vector<BlockSchema> DescribeBlocks()
{
    // the lists are made at their sizes and filled in place: a schema is not copied, and a vector that grew would copy
    // its elements where their move may throw
    const size_t count = static_cast<size_t>(std::count_if(
        std::begin(kBlocks), std::end(kBlocks), [](const BlockHandler &handler) { return handler.TypeCount > 0; }));
    std::vector<BlockSchema> blocks(count);
    size_t at = 0;
    for (const BlockHandler &handler : kBlocks)
    {
        if (handler.TypeCount == 0)
            continue;
        BlockSchema &block = blocks[at++];
        block.Name = handler.Name;
        DescribeBlock(handler, block.Schema);
        block.Parts = std::vector<BlockSchema::Part>(handler.TypeCount);
        for (size_t i = 0; i < handler.TypeCount; ++i)
            block.Parts[i].Table = handler.Types[i](block.Parts[i].Schema);
    }
    return blocks;
}

} // namespace SavegameBlocks

} // namespace Engine
} // namespace AGS
