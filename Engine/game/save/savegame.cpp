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
#include "game/save/savegame.h"

#include <algorithm>
#include <cassert>
#include <memory>
#include <vector>

#include "debug/debugger.h"
#include "debug/out.h"
#include "device/mousew32.h"
#include "font/fonts.h"
#include "game/audio/audio.h"
#include "game/audio/audio_clip.h"
#include "game/dialog/dialog.h"
#include "game/dialog/speech.h"
#include "game/dynobj/cc_audio_channel.h"
#include "game/dynobj/cc_audio_clip.h"
#include "game/dynobj/cc_character.h"
#include "game/dynobj/cc_dialog.h"
#include "game/dynobj/cc_gui.h"
#include "game/dynobj/cc_serializer.h"
#include "game/dynobj/script_restored_save_info.h"
#include "game/dynobj/script_shader.h"
#include "game/event.h"
#include "game/file.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_init.h"
#include "game/game_state.h"
#include "game/lib/string.h"
#include "game/render/draw.h"
#include "game/render/dynamic_sprite.h"
#include "game/render/overlay.h"
#include "game/render/shader_script.h"
#include "game/room_def.h"
#include "game/save/savegame_blocks.h"
#include "game/save/savegame_components.h"
#include "game/save/savegame_internal.h"
#include "game/script.h"
#include "game/system.h"
#include "game/translation.h"
#include "game/ui/button.h"
#include "game/ui/gui.h"
#include "game/ui/mouse.h"
#include "game/video/video.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "game/world/region.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "gfx/graphicsdriver.h"
#include "gfx/sprite_cache.h"
#include "gui/guibutton.h"
#include "main/engine.h"
#include "main/game_run.h"
#include "main/update.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "platform/base/sys_main.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/managed_object_pool.h"
#include "script/dynobj/script_user_object.h"
#include "script/script_runtime.h"
#include "util/common.h"
#include "util/compress.h"
#include "util/file.h"
#include "util/memory_compat.h"
#include "util/memorystream.h"
#include "util/stream.h"
#include "util/string_utils.h"
#include "util/timer.h"

using namespace AGS;
using namespace AGS::Common;
using namespace AGS::Engine;


namespace AGS
{
namespace Engine
{

// An upstream engine says "not an AGS save" of a save with the first signature, rather than misreading it
const String SavegameSource::Signature = "AGS Draconian saved game";
const String SavegameSource::LegacySignature = "Adventure Game Studio saved game v2";

SavegameDescription::SavegameDescription(const SavegameDescription &desc)
{
    Slot = desc.Slot;
    EngineName = (desc.EngineName);
    EngineVersion = desc.EngineVersion;
    GameGuid = desc.GameGuid;
    LegacyID = desc.LegacyID;
    GameTitle = desc.GameTitle;
    MainDataFilename = desc.MainDataFilename;
    MainDataVersion = desc.MainDataVersion;
    ColorDepth = desc.ColorDepth;
    UserText = desc.UserText;
    if (desc.UserImage)
        UserImage.reset(BitmapHelper::CreateBitmapCopy(desc.UserImage.get()));
}

RestoredData::RestoredData() : FPS(0), CursorID(0), CursorMode(0)
{
    memset(RoomLightLevels, 0, sizeof(RoomLightLevels));
    memset(RoomTintLevels, 0, sizeof(RoomTintLevels));
    memset(RoomZoomLevels1, 0, sizeof(RoomZoomLevels1));
    memset(RoomZoomLevels2, 0, sizeof(RoomZoomLevels2));
}

String GetSavegameErrorText(SavegameErrorType err)
{
    switch (err)
    {
    case kSvgErr_NoError: return "No error.";
    case kSvgErr_FileOpenFailed: return "File not found or could not be opened.";
    case kSvgErr_SignatureFailed: return "Not an AGS saved game or unsupported format.";
    case kSvgErr_FormatVersionNotSupported: return "Save format version not supported.";
    case kSvgErr_IncompatibleEngine: return "Save was written by incompatible engine, or file is corrupted.";
    case kSvgErr_GameGuidMismatch: return "Game GUID does not match, saved by a different game.";
    case kSvgErr_ComponentListOpeningTagFormat: return "Failed to parse opening tag of the components list.";
    case kSvgErr_ComponentListClosingTagMissing: return "Closing tag of the components list was not met.";
    case kSvgErr_ComponentOpeningTagFormat: return "Failed to parse opening component tag.";
    case kSvgErr_ComponentClosingTagFormat: return "Failed to parse closing component tag.";
    case kSvgErr_ComponentSizeMismatch: return "Component data size mismatch.";
    case kSvgErr_UnsupportedComponent: return "Unknown and/or unsupported component.";
    case kSvgErr_ComponentSerialization: return "Failed to write the savegame component.";
    case kSvgErr_ComponentUnserialization: return "Failed to restore the savegame component.";
    case kSvgErr_InconsistentFormat: return "Inconsistent format, or file is corrupted.";
    case kSvgErr_UnsupportedComponentVersion: return "Component data version not supported.";
    case kSvgErr_GameContentAssertion: return "Saved content does not match current game.";
    case kSvgErr_InconsistentData: return "Inconsistent save data, or file is corrupted.";
    case kSvgErr_InconsistentPlugin: return "One of the game plugins did not restore its game data correctly.";
    case kSvgErr_DifferentColorDepth: return "Saved with the engine running at a different colour depth.";
    case kSvgErr_GameObjectInitFailed: return "Game object initialization failed after save restoration.";
    case kSvgErr_ComponentUncompressedSizeMismatch: return "Uncompressed component data size mismatch.";
    case kSvgErr_InternalError: return "Internal program error.";
    default: return "Unknown error.";
    }
}

// A bitmap in a save is stored as width, height and color depth (three int32), followed by either
// the pixel data as they are (not compressed), or by a reserved int32, the size of the deflated data (int32)
// and the deflated pixel data (compressed). The reader must be told which one it is: components are
// stored uncompressed, because the whole component is compressed on its own, while the user's screenshot
// has a flag of its own (kSvgImage_Deflate).
// Returns null if a bitmap of such size cannot be created; the pixel data is not skipped then.
Bitmap *ReadBitmap(Stream *in, bool compressed)
{
    const int width = in->ReadInt32();
    const int height = in->ReadInt32();
    const int color_depth = in->ReadInt32();
    Bitmap *bmp = BitmapHelper::CreateBitmap(width, height, color_depth);
    if (bmp == nullptr)
        return nullptr;

    if (compressed)
    {
        in->ReadInt32(); // reserved
        size_t compressed_size = in->ReadInt32();
        inflate_decompress(bmp->GetDataForWriting(), bmp->GetWidth() * bmp->GetHeight() * bmp->GetBPP(), bmp->GetBPP(),
                           in, compressed_size);
    }
    else
    {
        PixelOp::ReadPixelData(in, bmp->GetDataForWriting(), bmp->GetWidth(), bmp->GetHeight(), bmp->GetBPP(),
                               bmp->GetPitch());
    }

    return bmp;
}

// Skips a bitmap block written by WriteBitmap (see ReadBitmap for the layout)
void SkipBitmap(Stream *in, bool compressed)
{
    int width = in->ReadInt32();
    int height = in->ReadInt32();
    int color_depth = in->ReadInt32();

    if (compressed)
    {
        in->ReadInt32(); // reserved
        size_t compressed_size = in->ReadInt32();
        in->Seek(compressed_size);
    }
    else
    {
        int bpp = (color_depth + 7) / 8;
        in->Seek(width * height * bpp);
    }
}

// Writes a bitmap block (see ReadBitmap for the layout). A compressed bitmap needs a seekable stream,
// because its data size is written back after the data.
void WriteBitmap(const Common::Bitmap *bmp, Stream *out, bool compressed)
{
    assert(bmp);
    if (!bmp)
        return;

    out->WriteInt32(bmp->GetWidth());
    out->WriteInt32(bmp->GetHeight());
    out->WriteInt32(bmp->GetColorDepth());

    if (compressed)
    {
        out->WriteInt32(0); // reserved
        soff_t size_pos = out->GetPosition();
        out->WriteInt32(0); // size placeholder
        deflate_compress(bmp->GetData(), bmp->GetWidth() * bmp->GetHeight() * bmp->GetBPP(), bmp->GetBPP(), out);
        soff_t end_pos = out->GetPosition();
        out->Seek(size_pos, kSeekBegin);
        out->WriteInt32(end_pos - size_pos - sizeof(int32_t));
        out->Seek(end_pos, kSeekEnd);
    }
    else
    {
        PixelOp::WritePixelData(bmp->GetBitmapData(), out);
    }
}

// The user image (screenshot) is stored as a flags int32 (kSvgImage_*), followed by a bitmap block if
// the "present" flag is set. Returns null if there is none.
Bitmap *RestoreUserImage(Stream *in)
{
    uint32_t flags = in->ReadInt32();
    if ((flags & kSvgImage_Present) != 0)
        return ReadBitmap(in, (flags & kSvgImage_Deflate) != 0);
    return nullptr;
}

void SkipUserImage(Stream *in)
{
    uint32_t flags = in->ReadInt32();
    if ((flags & kSvgImage_Present) != 0)
        SkipBitmap(in, (flags & kSvgImage_Deflate) != 0);
}

// Reads the save header, which follows the signature, for both formats (format.IsLegacy tells which signature the file
// has): the format's number (int32: the revision, or the legacy version), the file format block (in a legacy save
// since kSvgVersion_400_18), the environment info (engine name and version, game GUID and title, name and version of
// the main data file, color depth, legacy game id), and the user description (text and image). The parts not selected
// by 'elems' are skipped. Leaves the stream at the start of the game data. The offsets of the file format block, where
// it is present, let a reader skip what it does not know. A revision above the engine's, or below
// kSaveRev_LowestSupported, is refused once the environment info is read, so that the message names the engine that
// wrote the save.
HSaveError ReadDescription(Stream *in, SaveDataFormat &format, SavegameDescription &desc, SavegameDescElem elems)
{
    const int32_t number = in->ReadInt32();
    bool has_fileformat = true;
    if (format.IsLegacy)
    {
        const SavegameVersion svg_ver = static_cast<SavegameVersion>(number);
        if (svg_ver < kSvgVersion_LowestSupported || svg_ver > kSvgVersion_Current)
            return new SavegameError(kSvgErr_FormatVersionNotSupported, "Required: %d, supported: %d - %d.", svg_ver,
                                     kSvgVersion_LowestSupported, kSvgVersion_Current);
        format.LegacyVersion = svg_ver;
        format.Revision = kSaveRev_Legacy;
        has_fileformat = svg_ver >= kSvgVersion_400_18;
    }
    else
    {
        if (number < kSaveRev_First)
            return new SavegameError(kSvgErr_FormatVersionNotSupported, "Save revision %d, which no engine writes.",
                                     number);
        format.Revision = static_cast<SaveRevision>(number);
    }

    // File format info
    if (has_fileformat)
    {
        desc.Format.FileFormatOffset = in->GetPosition();
        desc.Format.FileFormatSize = in->ReadInt32();
        desc.Format.Flags = in->ReadInt32();
        desc.Format.EnvInfoOffset = in->ReadInt32();
        desc.Format.UserDescOffset = in->ReadInt32();
        desc.Format.GameDataOffset = in->ReadInt32();
    }

    // If env info offset is valid, then skip right to env info
    if (desc.Format.EnvInfoOffset > 0)
        in->Seek(desc.Format.EnvInfoOffset, kSeekBegin);

    // Environment information
    const soff_t env_info_pos = in->GetPosition();
    const uint32_t env_info_size = in->ReadInt32(); // size of the whole environment info block
    desc.EngineName = StrUtil::ReadString(in);
    desc.EngineVersion.SetFromString(StrUtil::ReadString(in));
    desc.GameGuid = StrUtil::ReadString(in);
    desc.GameTitle = StrUtil::ReadString(in);
    desc.MainDataFilename = StrUtil::ReadString(in);
    desc.MainDataVersion = (GameDataVersion)in->ReadInt32();
    desc.ColorDepth = in->ReadInt32();
    desc.LegacyID = in->ReadInt32();

    if (!format.IsLegacy && format.Revision > kSaveRev_Current)
        return new SavegameError(
            kSvgErr_FormatVersionNotSupported, "written by %s %s, save revision %d; this engine reads up to %d.",
            desc.EngineName.GetCStr(), desc.EngineVersion.LongString.GetCStr(), format.Revision, kSaveRev_Current);
    if (!format.IsLegacy && format.Revision < kSaveRev_LowestSupported)
        return new SavegameError(kSvgErr_FormatVersionNotSupported,
                                 "written by %s %s, save revision %d; this engine reads revisions %d to %d.",
                                 desc.EngineName.GetCStr(), desc.EngineVersion.LongString.GetCStr(), format.Revision,
                                 kSaveRev_LowestSupported, kSaveRev_Current);

    // If user desc offset is valid, then skip any remaining part
    // (this is in case there is some data that we do not support)
    const soff_t user_desc_pos =
        (desc.Format.UserDescOffset > 0u) ? desc.Format.UserDescOffset : (env_info_pos + env_info_size);
    in->Seek(user_desc_pos, kSeekBegin);

    // User description
    if (elems & kSvgDesc_UserText)
        desc.UserText = StrUtil::ReadString(in);
    else
        StrUtil::SkipString(in);

    if (elems & kSvgDesc_UserImage)
        desc.UserImage.reset(RestoreUserImage(in));
    else
        SkipUserImage(in);

    // Saves before kSvgVersion_400_18 have no file format block: derive its values from what was read
    if (!has_fileformat)
    {
        desc.Format.Flags = 0u;
        desc.Format.EnvInfoOffset = env_info_pos;
        desc.Format.UserDescOffset = user_desc_pos;
        desc.Format.GameDataOffset = in->GetPosition();
    }

    // Skip directly to the game state data
    // (this is in case there is some data that we do not support)
    if (has_fileformat)
    {
        in->Seek(desc.Format.GameDataOffset, kSeekBegin);
    }

    return HSaveError::None();
}

// Reads the signature at the start of the stream: true if it is the one this engine writes or the legacy one
// (is_legacy). The two differ in length and in their first bytes: the shorter is read first, and the rest of the longer
// only if the shorter does not match, so that a short file is not read past.
bool CheckSaveSignature(Stream *in, bool &is_legacy)
{
    const String &shorter = (SavegameSource::Signature.GetLength() < SavegameSource::LegacySignature.GetLength())
                                ? SavegameSource::Signature
                                : SavegameSource::LegacySignature;
    const String &longer =
        (&shorter == &SavegameSource::Signature) ? SavegameSource::LegacySignature : SavegameSource::Signature;
    String svg_sig = String::FromStreamCount(in, shorter.GetLength());
    if (svg_sig.Compare(shorter) == 0)
    {
        is_legacy = &shorter == &SavegameSource::LegacySignature;
        return true;
    }
    svg_sig.Append(String::FromStreamCount(in, longer.GetLength() - shorter.GetLength()));
    is_legacy = &longer == &SavegameSource::LegacySignature;
    return svg_sig.Compare(longer) == 0;
}

// Opens the save file, checks the signature and reads the header. 'src', if given, takes the open stream;
// otherwise the file is closed on return. 'desc', if given, receives the parts selected by 'elems'.
HSaveError OpenSavegameBase(const String &filename, SavegameSource *src, SavegameDescription *desc,
                            SavegameDescElem elems)
{
    UStream in(File::OpenFileRead(filename));
    if (!in.get())
        return new SavegameError(kSvgErr_FileOpenFailed, "Requested filename: %s.", filename.GetCStr());

    // Check saved game signature
    SaveDataFormat format;
    if (!CheckSaveSignature(in.get(), format.IsLegacy))
    {
        return new SavegameError(kSvgErr_SignatureFailed);
    }

    SavegameDescription temp_desc;
    HSaveError err = ReadDescription(in.get(), format, temp_desc, desc ? elems : kSvgDesc_None);
    if (!err)
        return err;

    if (src)
    {
        src->Filename = filename;
        src->DataFormat = format;
        src->InputStream.reset(in.release()); // give the stream away to the caller
        src->Format = temp_desc.Format;
    }
    if (desc)
    {
        if (elems & kSvgDesc_EnvInfo)
        {
            desc->EngineName = temp_desc.EngineName;
            desc->EngineVersion = temp_desc.EngineVersion;
            desc->GameGuid = temp_desc.GameGuid;
            desc->LegacyID = temp_desc.LegacyID;
            desc->GameTitle = temp_desc.GameTitle;
            desc->MainDataFilename = temp_desc.MainDataFilename;
            desc->MainDataVersion = temp_desc.MainDataVersion;
            desc->ColorDepth = temp_desc.ColorDepth;
        }
        if (elems & kSvgDesc_FileFormat)
            desc->Format = temp_desc.Format;
        if (elems & kSvgDesc_UserText)
            desc->UserText = temp_desc.UserText;
        if (elems & kSvgDesc_UserImage)
            desc->UserImage = std::move(temp_desc.UserImage);
    }
    return err;
}

bool DoesSavegameExist(const String &filename)
{
    return File::IsFile(filename);
}

HSaveError OpenSavegame(const String &filename, SavegameSource &src, SavegameDescription &desc, SavegameDescElem elems)
{
    return OpenSavegameBase(filename, &src, &desc, elems);
}

HSaveError OpenSavegame(const String &filename, SavegameDescription &desc, SavegameDescElem elems)
{
    return OpenSavegameBase(filename, nullptr, &desc, elems);
}

void ClearForRestore(Game &game)
{
    assert(&Game::Current() == &game);
    // the viewports and cameras, released before the pool that holds their script objects
    game.Viewports.FreeViewportsAndCameras();
    // the managed objects, the script shaders taking their numbers again in an empty registry
    ccUnregisterAllObjects();
    ScriptShaderProgram::ResetFreeIndexes();
    // Not cleared, a new game has none: the custom property values set during play, the do-once tokens, the room
    // states and the temporary room state, the button animations, the overlays, the dynamic sprites
}

HError StartGameToReadInto(Game &game)
{
    EngineServices &services = EngineServices::Current();
    assert(&Game::Current() == &game);
    HError err = StartGame(game, services.Config, (services.Debug.Flags & DBG_DEBUGMODE) != 0);
    if (!err)
        return err;
    ClearForRestore(game);
    return HError::None();
}

std::unique_ptr<Game> StartSaveBaseline(const Game &running)
{
    std::unique_ptr<Game> baseline = running.NewOnSameDefinition();
    HError err = HError::None();
    {
        CurrentGameScope aside(*baseline);
        err = StartGameToReadInto(*baseline);
    }
    if (!err)
    {
        Debug::Printf(kDbgMsg_Warn, "The save is written whole: a new game to compare it with could not be started: %s",
                      err->FullMessage().GetCStr());
        EndGame(*baseline);
        return nullptr;
    }
    return baseline;
}

void FillPreservedParams(PreservedParams &pp)
{
    Game &game = Game::Current();
    // preserve script data sizes
    pp.GlScDataSize = game.Scripts.Global->GetGlobalData().size();
    pp.ScriptModuleNames.resize(game.Scripts.NumModules);
    pp.ScMdDataSize.resize(game.Scripts.NumModules);
    for (size_t i = 0; i < game.Scripts.NumModules; ++i)
    {
        pp.ScriptModuleNames[i] = game.Scripts.Modules[i]->GetScriptName();
        pp.ScMdDataSize[i] = game.Scripts.Modules[i]->GetGlobalData().size();
    }
}

static HSaveError RestoreAudio(const RestoredData &r_data)
{
    Game &game = Game::Current();
    // Drop the preloaded clips of the music queue (they are unique_ptr, so this frees them);
    // the queue itself comes from the save, without the loaded clips
    for (int i = 0; i < game.Play.NewMusicQueueSize; ++i)
    {
        game.Play.NewMusicQueue[i].cachedClip = nullptr;
    }

    if (game.Play.AudioMasterVolume >= 0)
    {
        int temp_vol = game.Play.AudioMasterVolume;
        game.Play.AudioMasterVolume = -1; // reset to invalid state before re-applying
        System_SetVolume(temp_vol);
    }

    // Run audio clips on channels
    // these two crossfading parameters have to be temporarily reset
    const int cf_in_chan = game.Play.CrossfadingInChannel;
    const int cf_out_chan = game.Play.CrossfadingOutChannel;
    game.Play.CrossfadingInChannel = 0;
    game.Play.CrossfadingOutChannel = 0;

    for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
    {
        const RestoredData::ChannelInfo &chan_info = r_data.AudioChans[i];
        if (chan_info.ClipID < 0 && chan_info.FileName.IsEmpty())
            continue;

        if (chan_info.ClipID >= 0)
        {
            if ((size_t)chan_info.ClipID >= game.AudioClips.size())
            {
                return new SavegameError(kSvgErr_GameObjectInitFailed,
                                         "Invalid audio clip index: %d (clip count: %zu).", chan_info.ClipID,
                                         game.AudioClips.size());
            }

            int audio_type = chan_info.AudioType != AUDIOTYPE_UNDEFINED ? chan_info.AudioType
                                                                        : game.AudioClips[chan_info.ClipID].Type;
            // TODO: queueIfNoChannel is set here only because play_audio_clip then does not remove the clips of
            // this audio type from the queue, which was just restored; a parameter of its own would say it
            play_audio_clip(AudioPlayback(&game.AudioClips[chan_info.ClipID], audio_type), i, chan_info.Priority,
                            chan_info.Repeat, chan_info.Pos, true /* queueIfNoChannel */);
        }
        else
        {
            auto sound = load_sound_clip(chan_info.FileName, chan_info.BundlingType, chan_info.Repeat);
            if (sound)
                play_sound_on_channel(std::move(sound), i, chan_info.Priority, chan_info.Repeat, chan_info.Pos);
        }

        auto *playback = AudioChans::GetChannel(i);
        if (playback != nullptr)
        {
            playback->set_volume_direct(chan_info.VolAsPercent, chan_info.Vol);
            playback->set_speed(chan_info.Speed);
            playback->set_panning(chan_info.Pan);
            playback->xSource = chan_info.XSource;
            playback->ySource = chan_info.YSource;
            playback->maximumPossibleDistanceAway = chan_info.MaxDist;

            if ((chan_info.Flags & kSvgAudioPaused) != 0)
                playback->pause();
        }
    }
    if ((cf_in_chan > 0) && (AudioChans::GetChannel(cf_in_chan) != nullptr))
        game.Play.CrossfadingInChannel = cf_in_chan;
    if ((cf_out_chan > 0) && (AudioChans::GetChannel(cf_out_chan) != nullptr))
        game.Play.CrossfadingOutChannel = cf_out_chan;

    // If there were synced audio tracks, the time taken to load in the
    // different channels will have thrown them out of sync, so re-time it
    for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
    {
        auto *playback = AudioChans::GetChannelIfPlaying(i);
        int pos = r_data.AudioChans[i].Pos;
        if ((pos > 0) && (playback != nullptr))
        {
            playback->seek(pos);
        }
    }

    update_directional_sound_vol();
    return HSaveError::None();
}

void RestoreViewportsAndCameras(Game &game, const RestoredData &r_data)
{
    for (size_t i = 0; i < r_data.Cameras.size(); ++i)
    {
        const auto &cam_dat = r_data.Cameras[i];
        auto cam = game.Viewports.GetRoomCamera(i);
        cam->SetID(cam_dat.ID);
        if ((cam_dat.Flags & kSvgCamPosLocked) != 0)
            cam->Lock();
        else
            cam->Release();
        // Set size first, or offset position may clamp to the room
        cam->SetSize(Size(cam_dat.Width, cam_dat.Height));
        cam->SetAt(cam_dat.Left, cam_dat.Top);
        cam->SetRotation(cam_dat.Rotation);
        cam->SetPivot(cam_dat.Pivot);
        cam->SetPivotOffset(cam_dat.PivotOffset);
        // the saved handle as it is, as for a viewport: the save's managed pool holds the reference the camera had
        cam->SetShader(cam_dat.ShaderID, cam_dat.ShaderHandle);
    }
    for (size_t i = 0; i < r_data.Viewports.size(); ++i)
    {
        const auto &view_dat = r_data.Viewports[i];
        auto view = game.Viewports.GetRoomViewport(i);
        view->SetID(view_dat.ID);
        view->SetVisible((view_dat.Flags & kSvgViewportVisible) != 0);
        view->SetRect(RectWH(view_dat.Left, view_dat.Top, view_dat.Width, view_dat.Height));
        view->SetZOrder(view_dat.ZOrder);
        view->SetShader(view_dat.ShaderID, view_dat.ShaderHandle);
        // Restore camera link
        int cam_index = view_dat.CamID;
        if (cam_index < 0)
            continue;
        auto cam = game.Viewports.GetRoomCamera(cam_index);
        view->LinkCamera(cam);
        cam->LinkToViewport(view);
    }
    game.Viewports.InvalidateViewportZOrder();
}

// A callback that tests if DynamicSprite refers a valid dynamic sprite in cache, and resets it to
// sprite 0 if it does not. Used in a call to ccTraverseManagedObjects.
static void ValidateDynamicSprite(int handle, IScriptObject *obj)
{
    Game &game = Game::Current();
    ScriptDynamicSprite *dynsprite = static_cast<ScriptDynamicSprite *>(obj);
    if (dynsprite->slot < 0 || static_cast<uint32_t>(dynsprite->slot) >= game.SpriteInfos.size() ||
        !game.SpriteInfos[dynsprite->slot].IsDynamicSprite())
    {
        dynsprite->slot = 0; // 0 is a "safety placeholder" sprite id
    }
}

// Call a scripting event to let user validate the restored save: returns an error if the script cancels the
// restoration, or if it asks for a retry without some components (RestoredSaveInfo.RetryWithoutComponents), which this
// engine does not do
static HSaveError ValidateRestoredSave(const SavegameDescription &save_desc, const RestoredData &r_data)
{
    auto *save_info = new ScriptRestoredSaveInfo(
        (SaveRestorationFlags)(r_data.Result.RestoreFlags & kSaveRestore_ResultMask), save_desc, r_data.DataCounts,
        (r_data.Result.RestoreFlags & kSaveRestore_MismatchMask) != 0);
    int handle = ccRegisterManagedObject(save_info, save_info);
    ccAddObjectReference(handle); // add internal ref

    RuntimeScriptValue params[1] = {RuntimeScriptValue().SetScriptObject(save_info, save_info)};
    RunScriptFunctionInModules("validate_restored_save", 1, params); // TODO: run in room script too?

    const bool do_cancel = save_info->GetCancel();
    const SaveCmpSelection retry_ignore_cmp = save_info->GetRetryWithoutComponents();
    ccReleaseObjectReference(handle); // rem internal ref

    if (do_cancel)
    {
        return new SavegameError(kSvgErr_GameContentAssertion, r_data.Result.FirstMismatchError);
    }

    if (retry_ignore_cmp != 0)
    {
        return new SavegameError(kSvgErr_GameContentAssertion,
                                 "The game asked to retry the restore without some components "
                                 "(RestoredSaveInfo.RetryWithoutComponents: 0x%x), which this engine does not support.",
                                 static_cast<unsigned>(retry_ignore_cmp));
    }

    return HSaveError::None();
}

// Gives the plugins their data as the "Plugin Data" component holds it (WritePluginSaveData), in the component's
// version
static HSaveError DeliverPluginData(const std::vector<uint8_t> &data, int32_t version)
{
    Stream in(std::make_unique<VectorStream>(data));
    return ReadPluginSaveData(&in, static_cast<PluginSvgVersion>(version), static_cast<soff_t>(data.size()));
}

// Writes the blocks of a selection from the current game into a buffer, as a save holds them (not compressed), with
// every object of the entity lists (no baseline): the "Audio" block of a suspended game is read back into the running
// game (ResumeGame), not into a new one, which is what a baseline stands for; the components kept from the running game
// (ReadSaveIntoGame) never reach a file, and a game started to compare them with would cost a start for nothing.
static HSaveError WriteComponentsToBuffer(SaveCmpSelection select_cmp, std::vector<uint8_t> &buf)
{
    Stream out(std::make_unique<VectorStream>(buf, kStream_Write));
    return SavegameBlocks::WriteAll(&out, select_cmp, false, get_loop_counter(), nullptr);
}

// Reads the blocks that WriteComponentsToBuffer wrote into the current game, by the same block code as a save
static HSaveError ReadComponentsFromBuffer(const std::vector<uint8_t> &buf, SaveCmpSelection select_cmp,
                                           const PreservedParams &pp, RestoredData &r_data)
{
    Stream in(std::make_unique<VectorStream>(buf));
    return SavegameBlocks::ReadAll(&in, kSaveRev_Current, select_cmp, pp, r_data);
}

HSaveError ReadGameData(Stream *in, const SaveDataFormat &format, SaveCmpSelection select_cmp,
                        const PreservedParams &pp, RestoredData &r_data)
{
    if (format.IsLegacy)
        return SavegameComponents::ReadAll(in, format.LegacyVersion, select_cmp, pp, r_data);
    return SavegameBlocks::ReadAll(in, format.Revision, select_cmp, pp, r_data);
}

HSaveError PrescanGameData(Stream *in, const SaveDataFormat &format, SaveCmpSelection select_cmp,
                           const PreservedParams &pp, RestoredData &r_data)
{
    if (format.IsLegacy)
        return SavegameComponents::PrescanAll(in, format.LegacyVersion, select_cmp, pp, r_data);
    return SavegameBlocks::PrescanAll(in, format.Revision, select_cmp, pp, r_data);
}

void UpgradeRestoredGame(Game & /*game*/, SaveRevision /*saved*/)
{
    // No step yet. A change of meaning under an unchanged name adds one here, in the order of the revisions, with the
    // revision that brought it: if (saved < kSaveRev_X) { what a game read from an older save needs }
}

// Checks the cursor that the "Game State" block gave a restored game against the game's cursors: the restored game is
// entered with it (LoadRestoredRoom indexes the cursors with the look, set_cursor_mode takes the mode), after the games
// exchanged their contents, so a number out of range is refused here, where the running game goes on
static HSaveError CheckRestoredCursor(const Game &game, SaveCmpSelection select_cmp, const RestoredData &r_data)
{
    if ((select_cmp & kSaveCmp_GameState) == 0)
        return HSaveError::None();
    const size_t cursor_count = game.MouseCursors.size();
    if (r_data.CursorID < 0 || static_cast<size_t>(r_data.CursorID) >= cursor_count)
        return new SavegameError(kSvgErr_InconsistentData,
                                 "The saved mouse cursor %d is out of range (cursor count: %zu).", r_data.CursorID,
                                 cursor_count);
    if (r_data.CursorMode < 0 || static_cast<size_t>(r_data.CursorMode) >= cursor_count)
        return new SavegameError(kSvgErr_InconsistentData,
                                 "The saved cursor mode %d is out of range (cursor count: %zu).", r_data.CursorMode,
                                 cursor_count);
    return HSaveError::None();
}

// Checks a room state's script names against the room file's (CheckRestoredRoomNames), then gives it those
static HSaveError CheckRoomStateNames(int room_id, RoomState &state, bool saved_names,
                                      const RoomNamesReader &read_names)
{
    RoomDef def;
    HError read_err = read_names(room_id, def);
    if (!read_err)
    {
        Debug::Printf(kDbgMsg_Warn, "Restored save: the script names of room %d cannot be read, not checked: %s",
                      room_id, read_err->FullMessage().GetCStr());
        return HSaveError::None();
    }
    const SavedRoomNames in_file = RoomNamesOf(def);
    if (saved_names)
    {
        const SavedRoomNames in_save = RoomNamesOf(state);
        const struct
        {
            const char *Name;
            std::vector<String> SavedRoomNames::*List;
        } lists[] = {{"Objects", &SavedRoomNames::Objects},
                     {"Hotspots", &SavedRoomNames::Hotspots},
                     {"Regions", &SavedRoomNames::Regions},
                     {"Walkable Areas", &SavedRoomNames::WalkAreas},
                     {"Walk-behinds", &SavedRoomNames::WalkBehinds}};
        for (const auto &list : lists)
        {
            const std::vector<String> &saved = in_save.*list.List;
            const std::vector<String> &in_game = in_file.*list.List;
            for (size_t i = 0; i < std::min(saved.size(), in_game.size()); ++i)
            {
                if (saved[i].Compare(in_game[i]) != 0)
                    return ScriptNameMismatch(String::FromFormat("Room %d %s", room_id, list.Name), i, saved[i],
                                              in_game[i]);
            }
        }
    }
    GiveRoomNames(in_file, state);
    return HSaveError::None();
}

HSaveError CheckRestoredRoomNames(Game &game, SaveCmpSelection select_cmp, const RestoredData &r_data,
                                  const RoomNamesReader &read_names)
{
    if ((select_cmp & kSaveCmp_Rooms) != 0)
    {
        for (int i = 0; i < MAX_ROOMS; ++i)
        {
            if (!game.RoomStates[i])
                continue;
            HSaveError err = CheckRoomStateNames(i, *game.RoomStates[i], r_data.HasRoomNames, read_names);
            if (!err)
                return err;
        }
    }
    if ((select_cmp & kSaveCmp_ThisRoom) != 0 && r_data.Room >= MAX_ROOMS)
        return CheckRoomStateNames(r_data.Room, game.GetRoom().TempState, r_data.HasRoomNames, read_names);
    return HSaveError::None();
}

HSaveError ReadSaveIntoGame(Stream *in, const SaveDataFormat &format, SaveCmpSelection select_cmp,
                            const PreservedParams &pp, RestoredData &r_data, Game &running, Game &incoming)
{
    assert(&Game::Current() == &running);
    // The components that the restore does not take from the save are the running game's: written from it here, read
    // into the new game below by the same component code
    const SaveCmpSelection carried = static_cast<SaveCmpSelection>(~select_cmp & kSaveCmp_KeptWhenNotRestored);
    std::vector<uint8_t> carried_data;
    if (carried != kSaveCmp_None)
    {
        HSaveError err = WriteComponentsToBuffer(carried, carried_data);
        if (!err)
            return err;
    }

    CurrentGameScope aside(incoming);
    HError start_err = StartGameToReadInto(incoming);
    if (!start_err)
        return new SavegameError(start_err, kSvgErr_GameObjectInitFailed, "Failed to start a game to restore into.");
    // The surfaces on the room's backgrounds that the save's pool holds are attached to the room before it is loaded
    // (ScriptDrawingSurface::Unserialize): the list has the running room's length, as the running game's room had it,
    // left empty, when the save was read into it
    incoming.GetRoom().BgSurfaceHandles.assign(running.GetRoom().BgSurfaceHandles.size(), 0);
    if (carried != kSaveCmp_None)
    {
        RestoredData carried_r_data;
        HSaveError err = ReadComponentsFromBuffer(carried_data, carried, pp, carried_r_data);
        if (!err)
            return err;
    }

    HSaveError err = ReadGameData(in, format, select_cmp, pp, r_data);
    if (!err)
        return err;
    UpgradeRestoredGame(incoming, format.Revision);
    err = CheckRestoredCursor(incoming, select_cmp, r_data);
    if (!err)
        return err;
    err = CheckRestoredRoomNames(incoming, select_cmp, r_data, &ReadRoomFileScriptNames);
    if (!err)
        return err;

    // The scripts' global data: the save's, where it has some; the running game's for the rest: a script module that
    // the save does not hold, and the tail of one that the save holds shorter (RuntimeScript::CopyGlobalData copies no
    // more than the save holds), keep the running game's data (the user's decision, 2026-11-18; before PLAN.md 5.11
    // step 2 such a save went through the reload of the game file, which gave that data its compiled values). The
    // exchange puts it into the script instances.
    ScriptDataImage script_data = CaptureScriptData(running.Scripts);
    if (!r_data.GlobalScript.Data.empty())
        script_data.Global = std::move(r_data.GlobalScript.Data);
    for (auto &module_data : r_data.ScriptModules)
    {
        if (!module_data.second.Data.empty())
            script_data.Modules[module_data.first] = std::move(module_data.second.Data);
    }
    incoming.ScriptData = std::move(script_data);
    return HSaveError::None();
}

void KeepAcrossRestore(const Game &running, Game &incoming, bool has_options)
{
    // The game's values that the script or the play changed and that a save does not hold: the running game's.
    // Everything else that no block holds has a new game's value.
    if (has_options)
    {
        // A save of the revisions holds every option, and the reader gives the game those that a script may set. Two are
        // the running game's on purpose: OPT_SAVECOMPONENTSIGNORE, which governed this restore, and
        // OPT_AUTOTRANSPARSERSAID, which the translation in use sets (ApplyTranslation).
        for (int opt : {OPT_SAVECOMPONENTSIGNORE, OPT_AUTOTRANSPARSERSAID})
            incoming.Options[opt] = running.Options[opt];
    }
    else
    {
        // A legacy save holds the options up to OPT_HIGHESTOPTION_321 and OPT_LIPSYNCTEXT (ReadGameSetupStruct): the
        // others, which the script may have set, are the running game's. The restricted ones
        // (GameDef::GetRestrictedOptions), which no script sets, are among them, and the two above, on purpose.
        for (int opt = OPT_HIGHESTOPTION_321 + 1; opt < GameDef::MAX_OPTIONS; ++opt)
        {
            if (opt != OPT_LIPSYNCTEXT)
                incoming.Options[opt] = running.Options[opt];
        }
    }
    // the offsets of the buttons' images, which a button's view animation sets from its frame and no save holds (the
    // "GUI" block is carried, PLAN.md 5.12 step 4): a button that stopped on a frame with an offset stays drawn there
    for (size_t i = 0; i < std::min(incoming.GuiButtons.size(), running.GuiButtons.size()); ++i)
    {
        const GUIButton &was_button = running.GuiButtons[i];
        incoming.GuiButtons[i].SetImageOffset(was_button.GetImageOffsetX(), was_button.GetImageOffsetY());
    }
}

// What a restore keeps of the running game to give it back if the restored game is refused (ResumeGame), and the
// process's values that the restored game changes
struct SuspendedGame
{
    // The "Audio" component written from the running game, when the restore takes the audio from the save (the
    // running game's channels are stopped then), and the crossfade's channels, which stopping them clears
    bool HasAudio = false;
    std::vector<uint8_t> Audio;
    int CrossfadingInChannel = 0;
    int CrossfadingOutChannel = 0;
    // The plugins' data (WritePluginSaveData), when the game may refuse the restore (validate_restored_save) and the
    // restore takes the plugins' data from the save
    bool HasPluginData = false;
    std::vector<uint8_t> PluginData;
    // The engine's loop counter, which the restored game takes from the save
    uint32_t LoopCounter = 0u;
};

// Makes the running game, whose place the restored game takes next, stop showing, playing and exporting anything,
// keeping what ResumeGame needs to give it back: the room's leaving as scripts see it (LeaveRoomScreen: the fade-out,
// the "after fade-out" events), then its room suspended (SuspendRoom), the draw module's caches and the textures of its
// dynamic sprites dropped, the graphics driver's shaders deleted (RestoreShaders makes them again from the script
// objects), its audio stopped and kept as the "Audio" component, its plugins' data kept, its videos paused, its
// scripts unlinked. Nothing of the game itself changes but what the leaving events do.
static void SuspendRunningGame(SaveCmpSelection select_cmp, bool has_validate_cb, SuspendedGame &suspended)
{
    Game &game = Game::Current();
    if (game.DisplayedRoom >= 0)
    {
        LeaveRoomScreen();
        SuspendRoom();
    }

    clear_drawobj_cache(false /* reset everything */);
    game.DynamicSprites.ForEachSlot([](sprkey_t slot, Bitmap *) { clear_shared_texture(static_cast<uint32_t>(slot)); });
    dispose_all_custom_shaders();

    if ((select_cmp & kSaveCmp_Audio) != 0)
    {
        suspended.HasAudio = static_cast<bool>(WriteComponentsToBuffer(kSaveCmp_Audio, suspended.Audio));
        suspended.CrossfadingInChannel = game.Play.CrossfadingInChannel;
        suspended.CrossfadingOutChannel = game.Play.CrossfadingOutChannel;
        for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
        {
            stop_and_destroy_channel(i);
        }
    }

    if (has_validate_cb && ((select_cmp & kSaveCmp_Plugins) != 0))
    {
        Stream out(std::make_unique<VectorStream>(suspended.PluginData, kStream_Write));
        HSaveError err = WritePluginSaveData(&out);
        suspended.HasPluginData = static_cast<bool>(err);
        if (!err)
            Debug::Printf(kDbgMsg_Error, "The plugins' data could not be kept for a refused restore: %s",
                          err->FullMessage().GetCStr());
    }

    PauseGameVideos(game);
    suspended.LoopCounter = get_loop_counter();
    UnlinkAllScripts();
}

// Gives the room that was just loaded for a restored game what the save holds of the room as the game had changed it
// (the "Loaded Room State" component): the backgrounds and masks that the script drew on, the regions' light and tint,
// the walkable areas' scaling; and marks the room as entered by a restore, which runs no "enters screen" event
static void ApplyRestoredRoomChanges(Game &game, Room &room, const RestoredData &r_data)
{
    // Fixup the frame index, in case the restored room does not have enough background frames
    if (room.BgFrame < 0 || static_cast<size_t>(room.BgFrame) >= room.BgFrameCount)
        room.BgFrame = 0;

    for (size_t i = 0; i < std::min(room.BgImages.size(), r_data.RoomBkgScene.size()); ++i)
    {
        if (r_data.RoomBkgScene[i])
        {
            room.BgModified[i] = true;
            // Blit, don't replace image, in case we restored a image of different size
            room.BgImages[i]->Clear(0);
            room.BgImages[i]->Blit(r_data.RoomBkgScene[i].get());
        }
    }

    for (int i = 0; i < kNumRoomAreaTypes; ++i)
    {
        if (r_data.RoomMask[i])
        {
            room.MaskModified[i] = true;
            // Blit, don't replace mask, in case we restored a mask of different size
            room.CopyMask(static_cast<RoomAreaMask>(i), r_data.RoomMask[i].get());
        }
    }

    game.RoomChange.InNewRoom = kEnterRoom_RestoredSave; // don't run "enters screen" events
    // now that room has loaded, copy saved region light and tint levels in
    for (size_t i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        room.Regions[i].Light = r_data.RoomLightLevels[i];
        room.Regions[i].Tint = r_data.RoomTintLevels[i];
    }
    generate_light_table();

    // and the walkable areas' scaling (the far and the near zoom levels)
    for (size_t i = 0; i < MAX_WALK_AREAS; ++i)
    {
        room.WalkAreas[i].ScalingFar = r_data.RoomZoomLevels1[i];
        room.WalkAreas[i].ScalingNear = r_data.RoomZoomLevels2[i];
    }

    on_background_frame_change();
}

// The values of a restored game that the load of its room (load_new_room) sets as for a room that is entered, and that
// the save holds as the game had them: taken before the load and given back after it
struct KeptAcrossRoomLoad
{
    int GlobalScriptTimer = 0;   // the load sets -1
    Rect MouseBounds;            // the load sets none (Mouse_SetBounds)
    int AnimBackgroundDelay = 0; // game.anim_background_speed: the load sets the room file's
    int BgAnimWait = 0;          // the load sets the room file's delay
    int EnteredEdge = 0;         // the load sets -1: the edge events would run for a player still beyond the edge
    int PlayerRegionID = 0;      // the load sets 0: the region's "walks onto" event would run again
};

static KeptAcrossRoomLoad KeepAcrossRoomLoad(const Game &game, const Room &room)
{
    KeptAcrossRoomLoad kept;
    kept.GlobalScriptTimer = game.Play.GlobalScriptTimer;
    kept.MouseBounds = game.Play.MouseBounds;
    kept.AnimBackgroundDelay = room.AnimBackgroundDelay;
    kept.BgAnimWait = game.Play.BgAnimWait;
    kept.EnteredEdge = room.EnteredEdge;
    kept.PlayerRegionID = game.Play.PlayerRegionID;
    return kept;
}

static void GiveBackAfterRoomLoad(const KeptAcrossRoomLoad &kept, Game &game, Room &room)
{
    game.Play.GlobalScriptTimer = kept.GlobalScriptTimer;
    game.Play.MouseBounds = kept.MouseBounds;
    room.AnimBackgroundDelay = kept.AnimBackgroundDelay;
    game.Play.BgAnimWait = kept.BgAnimWait;
    room.EnteredEdge = kept.EnteredEdge;
    game.Play.PlayerRegionID = kept.PlayerRegionID;
}

// Loads the room that a restored game was saved in (none for a restart point: a placeholder), joins the save's script
// types with the running scripts' once the room's script is loaded, sets the saved cursor and the window's title, and
// gives the room what the save holds of it (ApplyRestoredRoomChanges). The values that loading a room sets as for a
// room that is entered keep the saved ones (KeptAcrossRoomLoad).
static void LoadRestoredRoom(EngineServices &services, Game &game, Room &room, RestoredData &r_data)
{
    const KeptAcrossRoomLoad kept = KeepAcrossRoomLoad(game, room);
    // load the room the game was saved in
    game.DisplayedRoom = r_data.Room;
    if (game.DisplayedRoom >= 0)
    {
        load_new_room(game.DisplayedRoom, nullptr);
    }
    else
    {
        set_room_placeholder();
    }

    // Apply restored RTTI placeholder, after current room was loaded;
    // remap typeids in the deserialized managed objects, where necessary
    std::unordered_map<uint32_t, uint32_t> loc_l2g, type_l2g;
    RuntimeScript::JoinRTTI(r_data.GenRTTI, loc_l2g, type_l2g);
    pool.RemapTypeids(type_l2g);

    GiveBackAfterRoomLoad(kept, game, room);

    set_cursor_mode(r_data.CursorMode);
    set_cursor_look(r_data.CursorID, true);
    if (game.Def().HasCursorRole(r_data.CursorID, kCursorRole_UseInv))
        SetActiveInventory(game.PlayerChar->ActiveInventory);
    // precache current cursor
    services.Sprites.PrecacheSprite(game.MouseCursors[r_data.CursorID].Sprite);

    services.Platform->SetWindowTitle(game.Play.GameName);

    if (game.DisplayedRoom >= 0)
        ApplyRestoredRoomChanges(game, room, r_data);
}

// Makes the restored game, which the exchange made the running one, ready to play: the plugins' data and the
// engine's values that the save holds given, the scripts linked, the room loaded, audio started, shaders, GUIs,
// viewports, then the script's validation (validate_restored_save) with the restored state live and the plugins'
// post-restore event. An error is the script's refusal or a failure: the caller then gives the game that was running
// back (LeaveEnteredGame, ResumeGame).
static HSaveError EnterRestoredGame(const PreservedParams &pp, RestoredData &r_data, SaveCmpSelection select_cmp)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    Room &room = Room::Current();
    // What the components gave the process when the save was read into the running game, before anything else
    if (r_data.HasLoopCounter)
        set_loop_counter(r_data.LoopCounter);
    if (r_data.HasPluginData)
    {
        HSaveError err = DeliverPluginData(r_data.PluginData, r_data.PluginDataVersion);
        if (!err)
            return err;
    }

    // Keep the debug mode on if the engine was started in it, whatever the save had
    if (services.Debug.Flags & DBG_DEBUGMODE)
        game.Play.DebugMode = 1;
    // The error text in the translation in use, which no save holds and a game started aside does not have yet
    TranslateGameErrorText(game);

    // Move the restored dynamic surfaces to where the engine keeps them
    const size_t dynamic_surface_count = std::min((size_t)MAX_DYNAMIC_SURFACES, r_data.DynamicSurfaces.size());
    for (size_t i = 0; i < dynamic_surface_count; ++i)
    {
        game.DynamicSurfaces[i] = std::move(r_data.DynamicSurfaces[i]);
    }

    // Rebuild GUI links to child controls
    GUIRefCollection gui_control_refs(game.GuiButtons, game.GuiInvWindows, game.GuiLabels, game.GuiListBoxes,
                                      game.GuiSliders, game.GuiTextBoxes);
    GUI::RebuildGUI(game.Guis, gui_control_refs);

    // Register any static script objects missing from the restored managed pool
    RegisterMissingManagedObjects(game);

    // Link the scripts again (SuspendRunningGame unlinked them); their global data is the restored game's already
    // (the exchange put it into the script instances)
    HError err = LinkGlobalScripts();
    if (!err)
    {
        return new SavegameError(err, kSvgErr_GameObjectInitFailed, "Failed to link script modules");
    }

    setup_player_character(game.PlayerCharacterID);

    LoadRestoredRoom(services, game, room, r_data);

    if ((select_cmp & kSaveCmp_Audio) != 0)
    {
        HSaveError err = RestoreAudio(r_data);
        if (!err)
            return err;
    }

    RestoreShaders();

    adjust_fonts_for_render_mode(game.Options[OPT_ANTIALIASFONTS] != 0);

    restore_characters();
    restore_movelists();
    restore_overlays();

    prepare_gui_runtime(false /* not startup */);

    RestoreViewportsAndCameras(game, r_data);
    set_game_speed(r_data.FPS);

    // Run fixups over managed objects if necessary
    if ((select_cmp & kSaveCmp_DynamicSprites) == 0)
    {
        // If dynamic sprite images were not restored from this save, then invalidate all
        // DynamicSprite objects in the managed pool
        ccTraverseManagedObjects(ScriptDynamicSprite::TypeID, ValidateDynamicSprite);
    }

    // After all of the game logical state is initialized and reapplied values from save,
    // call a "validate" script callback, to let user check the restored save
    // and make final decision: whether to continue with the game, or cancel the restoration.
    HSaveError validate_err = ValidateRestoredSave(pp.Desc, r_data);
    if (!validate_err)
        return validate_err;

    // Run optional plugin event, reporting game restored
    pl_run_plugin_hooks(kPluginEvt_PostRestoreGame, 0);

    // Next load up any immediately required resources
    // If this is a restart point and no room was loaded, then load startup room
    if (game.DisplayedRoom < 0)
    {
        load_new_room(game.PlayerChar->Room, game.PlayerChar);
        first_room_initialization();
    }

    Mouse::SetMoveLimit(game.Play.MouseBounds); // apply mouse bounds

    // Apply accessibility options, must be done last, because some
    // may override restored game settings
    ApplyAccessibilityOptions(game.Play, services.Config);
    // Applies behavior options, also hacks and backwards compatibility fixes
    ApplyBehaviorOptions(game.Play, services.Config);
    GUI::Options.ApplyTextDirection = game.Play.GetRBSwitches()[kRBO_ApplyGUITextDirection];

    game.Play.ClearIgnoreInput(); // don't keep ignored input after save restore
    update_polled_stuff();

    return HSaveError::None();
}

// Fixes up a requested component selection, in case we must override or
// substitute something internally.
static SaveCmpSelection FixupCmpSelection(SaveCmpSelection select_cmp)
{
    // If kSaveCmp_DynamicSprites is not set, then set kSaveCmp_ObjectSprites,
    // to ensure that object-owned images are still serialized.
    return (SaveCmpSelection)(select_cmp | kSaveCmp_ObjectSprites * ((select_cmp & kSaveCmp_DynamicSprites) == 0));
}

// Releases what entering the restored game built in the process for it (EnterRestoredGame), before the game that was
// running takes its place again: its room suspended (SuspendRoom) if it loaded one, its audio channels stopped if it
// started them, the draw module's caches, the textures of its dynamic sprites and the driver's shaders dropped, its
// scripts unlinked. No script event runs and the screen does not fade. Returns whether it had loaded a room.
static bool LeaveEnteredGame(SaveCmpSelection select_cmp)
{
    Game &game = Game::Current();
    const bool had_room = game.DisplayedRoom >= 0;
    if (had_room)
        SuspendRoom();
    if ((select_cmp & kSaveCmp_Audio) != 0)
    {
        for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
        {
            stop_and_destroy_channel(i);
        }
    }
    clear_drawobj_cache(false /* reset everything */);
    game.DynamicSprites.ForEachSlot([](sprkey_t slot, Bitmap *) { clear_shared_texture(static_cast<uint32_t>(slot)); });
    dispose_all_custom_shaders();
    UnlinkAllScripts();
    return had_room;
}

// Gives the game that was running, which the exchange made the running one again after a refused restore, back to play
// as it was: what SuspendRunningGame released or kept is built again or given back (the scripts linked, the room on
// screen again, the cursor, the window's title, the fonts' render mode, the GUIs' and inventory items' sprite
// notifications, the overlays and the shaders, the audio and the plugins' data kept, the videos, the game speed, the
// mouse's area, the GUIs' text direction, the loop counter), the room counter goes one up (code up the stack compares
// it to tell that the room changed: the room's derived state was rebuilt), and the screen fades in as after a restore
// (kEnterRoom_RestoredSave: no "enters screen" event). The plugins are told that the game's room is entered again if the
// restored game had told them of its own (entered_other_room).
static void ResumeGame(const SuspendedGame &suspended, bool entered_other_room)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    set_loop_counter(suspended.LoopCounter);
    if (suspended.HasPluginData)
    {
        HSaveError err = DeliverPluginData(suspended.PluginData, kPluginSvgVersion_36115);
        if (!err)
            Debug::Printf(kDbgMsg_Error, "The plugins' data could not be given back after a refused restore: %s",
                          err->FullMessage().GetCStr());
    }

    HError err = LinkGlobalScripts();
    if (!err)
        quitprintf("Unable to link the game's scripts again after a refused restore:\n%s",
                   err->FullMessage().GetCStr());

    if (game.DisplayedRoom >= 0)
        ResumeRoom();

    const int cursor_mode = game.Cursor.Mode;
    const int cursor_look = game.Cursor.Look;
    set_cursor_mode(cursor_mode);
    set_cursor_look(cursor_look, true);
    if (game.Def().HasCursorRole(cursor_look, kCursorRole_UseInv))
        SetActiveInventory(game.PlayerChar->ActiveInventory);

    services.Platform->SetWindowTitle(game.Play.GameName);
    adjust_fonts_for_render_mode(game.Options[OPT_ANTIALIASFONTS] != 0);
    RegisterGuiSpriteCallbacks(game);
    GUI::Options.DisabledStyle = static_cast<GuiDisableStyle>(game.Options[OPT_DISABLEOFF]);
    GUIE::MarkAllGUIForUpdate(true, true);
    restore_overlays();
    RestoreShaders();

    if (suspended.HasAudio)
    {
        game.Play.CrossfadingInChannel = suspended.CrossfadingInChannel;
        game.Play.CrossfadingOutChannel = suspended.CrossfadingOutChannel;
        PreservedParams pp;
        RestoredData r_data;
        HSaveError audio_err = ReadComponentsFromBuffer(suspended.Audio, kSaveCmp_Audio, pp, r_data);
        if (audio_err)
            audio_err = RestoreAudio(r_data);
        if (!audio_err)
            Debug::Printf(kDbgMsg_Error, "The audio could not be given back after a refused restore: %s",
                          audio_err->FullMessage().GetCStr());
    }

    set_game_speed(game.FramesPerSecond);
    Mouse::SetMoveLimit(game.Play.MouseBounds);
    GUI::Options.ApplyTextDirection = game.Play.GetRBSwitches()[kRBO_ApplyGUITextDirection];

    services.RoomChangeCount++;
    if (game.DisplayedRoom >= 0)
    {
        if (game.RoomChange.InNewRoom == kEnterRoom_None)
            game.RoomChange.InNewRoom = kEnterRoom_RestoredSave;
        if (entered_other_room)
            pl_run_plugin_hooks(kPluginEvt_EnterRoom, game.DisplayedRoom);
    }
}

HSaveError RestoreGameState(Stream *in, const SaveDataFormat &format, const SavegameDescription &desc,
                            SaveCmpSelection select_cmp)
{
    Game &running = Game::Current();
    select_cmp = FixupCmpSelection(select_cmp);
    const bool has_validate_cb = DoesScriptFunctionExistInModules("validate_restored_save");

    PreservedParams pp(desc);
    FillPreservedParams(pp);
    RestoredData r_data;
    // Every restore reads into a new game, whose entities that the save does not have keep their starting state: a save
    // with fewer of them is allowed when the game's script can validate it
    r_data.Result.RestoreFlags = (SaveRestorationFlags)(kSaveRestore_AllowMismatchLess * has_validate_cb);

    // 1, 2: a second game, started from the running one's definition, aside, and the save read into it; an error leaves
    // the running game as it was
    std::unique_ptr<Game> incoming = running.NewOnSameDefinition();
    HSaveError err = ReadSaveIntoGame(in, format, select_cmp, pp, r_data, running, *incoming);
    if (!err)
    {
        EndGame(*incoming);
        return err;
    }

    // 3, 4: the running game suspended, what it keeps across a restore given to the restored one, the contents
    // exchanged
    // From here the running game is suspended for another one, which the code up the stack must be able to tell
    // (RunScriptFunction, RunEventInModules, new_room), also when the restored game is refused and this one resumes
    EngineServices::Current().GameRestoredCount++;
    SuspendedGame suspended;
    SuspendRunningGame(select_cmp, has_validate_cb, suspended);
    KeepAcrossRestore(running, *incoming, r_data.HasOptions);
    running.ExchangeContents(*incoming);

    // 5: the restored game entered; 6: on a refusal or a failure, the game that was running is given back
    err = EnterRestoredGame(pp, r_data, select_cmp);
    if (!err)
    {
        const bool entered_other_room = LeaveEnteredGame(select_cmp);
        running.ExchangeContents(*incoming);
        ResumeGame(suspended, entered_other_room);
    }
    EndGame(*incoming);
    return err;
}

HError RestartGameFromDefinition()
{
    EngineServices &services = EngineServices::Current();
    Game &running = Game::Current();
    // a restart asked for in "game_start": the new game's "game_start" would ask for one again, without end
    if (running.DisplayedRoom < 0)
        return new Error("A game cannot be restarted from its definition before its first room is loaded (in "
                         "game_start), unless it has a restart point.");

    // 1: a new game, started from the running one's definition, aside; an error leaves the running game as it was. Its
    // script data image is empty: the exchange gives the script instances their compiled data.
    std::unique_ptr<Game> incoming = running.NewOnSameDefinition();
    HError err = HError::None();
    {
        CurrentGameScope aside(*incoming);
        err = StartGame(*incoming, services.Config, (services.Debug.Flags & DBG_DEBUGMODE) != 0);
    }
    if (!err)
    {
        EndGame(*incoming);
        return err;
    }

    // 2, 3: the running game suspended as for a restore (its room's fade-out and "after fade-out" events, its audio
    // stopped, its scripts unlinked), the contents exchanged. Nothing refuses the new game, so nothing is kept for a
    // resume. The restart counts as a restore for the code up the stack (RestoreGameState).
    services.GameRestoredCount++;
    SuspendedGame suspended;
    SuspendRunningGame(kSaveCmp_All, false /* no validation */, suspended);
    running.ExchangeContents(*incoming);

    // 4: the new game entered as the engine's first start enters its game, and the game that was running ended
    EnterNewGame();
    EndGame(*incoming);
    return HError::None();
}

HSaveError PrescanSaveState(Stream *in, const SaveDataFormat &format, const SavegameDescription &desc,
                            SaveCmpSelection select_cmp)
{
    select_cmp = FixupCmpSelection(select_cmp);
    const bool has_validate_cb = DoesScriptFunctionExistInModules("validate_restored_save");

    PreservedParams pp(desc);
    RestoredData r_data;
    FillPreservedParams(pp);

    // A save with fewer entities than the game is allowed when the game's script can validate it, as for a restore
    r_data.Result.RestoreFlags = (SaveRestorationFlags)(kSaveRestore_AllowMismatchLess * has_validate_cb);

    HSaveError err = PrescanGameData(in, format, select_cmp, pp, r_data);
    if (!err)
    {
        return err;
    }

    if (has_validate_cb)
    {
        // After we have prescanned and gathered save info,
        // call a "validate" script callback, to let user check the restored save
        // and make final decision: whether it is considered compatible or not.
        err = ValidateRestoredSave(pp.Desc, r_data);
    }
    return err;
}

HSaveError ReadSaveDescription(const String &filename, SavegameDescription &desc, SavegameDescElem elems)
{
    return OpenSavegame(filename, desc, elems);
}

HSaveError RestoreSavegame(const String &filename, SaveCmpSelection select_cmp)
{
    SavegameSource src;
    SavegameDescription desc;
    HSaveError err = OpenSavegame(filename, src, desc, (SavegameDescElem)(kSvgDesc_FileFormat | kSvgDesc_EnvInfo));
    if (!err)
        return err;

    err = RestoreGameState(src.InputStream.get(), src.DataFormat, desc, select_cmp);
    return err;
}

// Writes the user image block (see RestoreUserImage): the flags, and the bitmap if there is one
void WriteUserImage(Stream *out, const Bitmap *screenshot, bool compress)
{
    uint32_t flags = (screenshot != nullptr) * kSvgImage_Present | compress * kSvgImage_Deflate;
    out->WriteInt32(flags);

    if (screenshot)
        WriteBitmap(screenshot, out, compress);
}

// Writes the file format block (see SavegameFileFormat): at FileFormatOffset if it is set (which seeks there),
// at the current position otherwise. The stream is left after the block.
void WriteFileFormat(Stream *out, const SavegameFileFormat &file_format)
{
    if (file_format.FileFormatOffset > 0)
        out->Seek(file_format.FileFormatOffset, kSeekBegin);

    out->WriteInt32(file_format.FileFormatSize);
    out->WriteInt32(file_format.Flags);
    out->WriteInt32(file_format.EnvInfoOffset);
    out->WriteInt32(file_format.UserDescOffset);
    out->WriteInt32(file_format.GameDataOffset);
}

// Writes the save header that follows the signature (see ReadDescription for the layout). The file format
// block is only a placeholder here, since the offset of the game data is not known yet: 'file_format'
// receives the offsets known so far, and the caller writes the block again when the save is finished.
// The screenshot is always compressed.
void WriteDescription(Stream *out, const String &user_text, const Bitmap *user_image, SavegameFileFormat &file_format)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    // The save format's revision
    out->WriteInt32(kSaveRev_Current);
    soff_t file_format_pos = out->GetPosition();
    WriteFileFormat(out, SavegameFileFormat()); // write placeholder
    // Environment information
    soff_t env_info_pos = out->GetPosition();
    out->WriteInt32(0); // size placeholder
    // TODO: the environment info is read from global objects (game, engine version, resource paths);
    // pass it as arguments instead
    StrUtil::WriteString(get_engine_name(), out);
    StrUtil::WriteString(services.Version.LongString, out);
    StrUtil::WriteString(game_def.Guid, out);
    StrUtil::WriteString(game_def.Name, out);
    StrUtil::WriteString(services.ResPaths.GamePak.Name, out);
    out->WriteInt32(game.LoadedDataVersion);
    out->WriteInt32(game_def.GetColorDepth());
    out->WriteInt32(game_def.UniqueID);
    // Write the size of the environment info block into its placeholder
    soff_t env_info_end_pos = out->GetPosition();
    out->Seek(env_info_pos, kSeekBegin);
    out->WriteInt32(env_info_end_pos - env_info_pos);
    out->Seek(env_info_end_pos, kSeekBegin);
    // User description
    soff_t user_desc_pos = out->GetPosition();
    StrUtil::WriteString(user_text, out);
    WriteUserImage(out, user_image, true /* always compress screenshots */);

    // Fill few known fields for SavegameFileFormat
    file_format.FileFormatOffset = file_format_pos;
    file_format.FileFormatSize = env_info_pos - file_format_pos;
    file_format.EnvInfoOffset = env_info_pos;
    file_format.UserDescOffset = user_desc_pos;
}

std::unique_ptr<Stream> StartSavegame(const String &filename, const String &user_text, const Bitmap *user_image,
                                      SavegameFileFormat &file_format)
{
    auto out = File::CreateFile(filename);
    if (!out)
        return nullptr;

    // Savegame signature
    out->Write(SavegameSource::Signature.GetCStr(), SavegameSource::Signature.GetLength());
    // Write description block
    WriteDescription(out.get(), user_text, user_image, file_format);
    return out;
}

void DoBeforeSave()
{
    if (Game::Current().DisplayedRoom >= 0)
    {
        // update the current room script's data segment copy
        if (Room::Current().Script)
            save_room_data_segment();
    }
}

void SaveGameState(Stream *out, SaveCmpSelection select_cmp, bool compress)
{
    select_cmp = FixupCmpSelection(select_cmp);

    DoBeforeSave();
    // The objects of the entity lists that equal a new game's are left out: a restore reads the save into a game started
    // by the same function (StartGameToReadInto), which has them so. The baseline is current only while it starts; the
    // writer reads the running game as the current one.
    std::unique_ptr<Game> baseline;
    if (SavegameBlocks::HoldsEntityLists(select_cmp))
        baseline = StartSaveBaseline(Game::Current());
    SavegameBlocks::WriteAll(out, select_cmp, compress, get_loop_counter(), baseline.get());
    if (baseline)
        EndGame(*baseline);
}

// Reads the layout written by WritePluginSaveData (kPluginSvgVersion_36115 and later), giving each
// plugin its own data by name. Before that version a plugin's data was not delimited, so every plugin
// subscribed to the restore event is given a stream section that runs to the end of the component.
HSaveError ReadPluginSaveData(Stream *in, PluginSvgVersion svg_ver, soff_t max_size)
{
    const soff_t start_pos = in->GetPosition();
    const soff_t end_pos = start_pos + max_size;

    if (svg_ver >= kPluginSvgVersion_36115)
    {
        // IMPORTANT: we have to use an intermediate vector here for plugin data,
        // because we need to safeguard a stream section, but the savegame stream is
        // restricted from Seeking, as it may be doing decompression right in memory.
        std::vector<uint8_t> plugin_data;
        int num_plugins_read = in->ReadInt32();
        soff_t cur_pos = start_pos;
        while ((num_plugins_read--) > 0 && (cur_pos < end_pos))
        {
            String pl_name = StrUtil::ReadString(in);
            size_t data_size = in->ReadInt32();
            soff_t data_start = in->GetPosition();

            try
            {
                // Allocate enough to read data_size, but then trim if read less
                plugin_data.resize(data_size);
                plugin_data.resize(in->Read(plugin_data.data(), data_size));
                auto guard_stream = std::make_unique<Stream>(std::make_unique<VectorStream>(plugin_data, kStream_Read));
                int32_t file_handle = add_file_stream(std::move(guard_stream), "RestoreGame");
                pl_run_plugin_hook_by_name(pl_name, kPluginEvt_RestoreGame, file_handle);
                close_file_stream(file_handle, "RestoreGame");
                guard_stream = nullptr;
            }
            catch (std::runtime_error ex)
            {
                return new SavegameError(kSvgErr_InternalError, String(ex.what()));
            }

            // Read-out until the end of plugin data, in case it ended up reading not in the end
            cur_pos = data_start + data_size;
            in->ReadByteCount(cur_pos - in->GetPosition());
        }
    }
    else
    {
        // NOTE: we assume that the old save format won't be found in a compressed save,
        // so we can use StreamSection here. Fix the code below if this assumption becomes incorrect.
        String pl_name;
        for (uint32_t pl_index = 0; pl_query_next_plugin_for_event(kPluginEvt_RestoreGame, pl_index, pl_name);
             ++pl_index)
        {
            try
            {
                auto guard_stream = std::make_unique<Stream>(
                    std::make_unique<StreamSection>(in->GetStreamBase(), in->GetPosition(), end_pos));
                int32_t file_handle = add_file_stream(std::move(guard_stream), "RestoreGame");
                pl_run_plugin_hook_by_index(pl_index, kPluginEvt_RestoreGame, file_handle);
                close_file_stream(file_handle, "RestoreGame");
            }
            catch (std::runtime_error ex)
            {
                return new SavegameError(kSvgErr_InternalError, String(ex.what()));
            }
        }
    }

    return HSaveError::None();
}

// Layout: the number of plugins (int32), then for each of them its name (string), the data size (int32)
// and the data. The plugins are the ones subscribed to the save event, in the order the plugin engine lists them.
HSaveError WritePluginSaveData(Stream *out)
{
    uint32_t num_plugins_wrote = 0;
    String pl_name;
    for (uint32_t pl_index = 0; pl_query_next_plugin_for_event(kPluginEvt_SaveGame, pl_index, pl_name); ++pl_index)
    {
        // NOTE: we don't care if they really write anything,
        // but count them so long as they subscribed to AGSE_SAVEGAME
        num_plugins_wrote++;
    }
    out->WriteInt32(num_plugins_wrote); // number of plugins subscribed to the save event

    // IMPORTANT: we have to use an intermediate vector here for plugin data,
    // because we need to prepend its size, but the savegame stream is
    // restricted from Seeking, as it may be doing compression right in memory.
    std::vector<uint8_t> plugin_data;
    for (uint32_t pl_index = 0; pl_query_next_plugin_for_event(kPluginEvt_SaveGame, pl_index, pl_name); ++pl_index)
    {
        // Let the plugin write its data into a memory stream
        // TODO: implement a size limit for plugin data (now it is not limited, a plugin may write any amount):
        // * support a limit in VectorStream
        // * define a reasonable default limit (e.g. 16-32 MB)
        // * compare with system memory?
        plugin_data.clear();

        try
        {
            auto guard_stream = std::make_unique<Stream>(std::make_unique<VectorStream>(plugin_data, kStream_Write));
            int32_t file_handle = add_file_stream(std::move(guard_stream), "SaveGame");
            pl_run_plugin_hook_by_index(pl_index, kPluginEvt_SaveGame, file_handle);
            close_file_stream(file_handle, "SaveGame");
            guard_stream = nullptr;
        }
        catch (std::runtime_error ex)
        {
            return new SavegameError(kSvgErr_InternalError, String(ex.what()));
        }

        // Write a header for plugin data
        StrUtil::WriteString(pl_name, out);
        out->WriteInt32(plugin_data.size()); // data size
        out->Write(plugin_data.data(), plugin_data.size());
    }

    return HSaveError::None();
}

HSaveError SaveGame(const String &filename, const String &user_text, const Bitmap *user_image,
                    SaveCmpSelection select_cmp, bool compress_data)
{
    SavegameFileFormat file_format;
    file_format.Flags = kSvgFmt_DeflateComponents * compress_data;
    std::unique_ptr<Stream> out(StartSavegame(filename, user_text, user_image, file_format));
    if (!out)
        return new SavegameError(kSvgErr_FileOpenFailed, "Requested filename: %s.", filename.GetCStr());

    file_format.GameDataOffset = out->GetPosition();
    SaveGameState(out.get(), select_cmp, compress_data);

    // Finalize the save file, write the composed file format block over its placeholder
    WriteFileFormat(out.get(), file_format);
    return HSaveError::None();
}

//=============================================================================
//
// RestoredSaveInfo API
//
//=============================================================================

} // namespace Engine
} // namespace AGS

#include "debug/debug_log.h"

bool SaveInfo_GetCancel(ScriptRestoredSaveInfo *info)
{
    return info->GetCancel();
}

void SaveInfo_SetCancel(ScriptRestoredSaveInfo *info, bool cancel)
{
    info->SetCancel(cancel);
}

int SaveInfo_GetRetryWithoutComponents(ScriptRestoredSaveInfo *info)
{
    return info->GetRetryWithoutComponents();
}

void SaveInfo_SetRetryWithoutComponents(ScriptRestoredSaveInfo *info, int cmp_selection)
{
    info->SetRetryWithoutComponents(static_cast<SaveCmpSelection>(cmp_selection));
}

bool SaveInfo_HasExtraData(ScriptRestoredSaveInfo *info)
{
    return (info->GetResult() & kSaveRestore_ExtraDataInSave) != 0;
}

bool SaveInfo_HasMissingData(ScriptRestoredSaveInfo *info)
{
    return (info->GetResult() & kSaveRestore_MissingDataInSave) != 0;
}

bool SaveInfo_IsPrescan(ScriptRestoredSaveInfo *info)
{
    return (info->GetResult() & kSaveRestore_Prescan) != 0;
}

int SaveInfo_GetSlot(ScriptRestoredSaveInfo *info)
{
    return info->GetDesc().Slot;
}

const char *SaveInfo_GetDescription(ScriptRestoredSaveInfo *info)
{
    return CreateNewScriptString(info->GetDesc().UserText.GetCStr());
}

const char *SaveInfo_GetEngineVersion(ScriptRestoredSaveInfo *info)
{
    return CreateNewScriptString(info->GetDesc().EngineVersion.LongString.GetCStr());
}

const char *SaveInfo_GetGameVersion(ScriptRestoredSaveInfo *info)
{
    return CreateNewScriptString(
        (info->GetCounts().GameInfo.count("version") > 0) ? info->GetCounts().GameInfo.at("version").GetCStr() : "");
}

int SaveInfo_GetAudioClipTypeCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().AudioClipTypes;
}

int SaveInfo_GetCharacterCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().Characters;
}

int SaveInfo_GetDialogCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().Dialogs;
}

int SaveInfo_GetGUICount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().GUIs;
}

int SaveInfo_GetGUIControlCount(ScriptRestoredSaveInfo *info, int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= info->GetCounts().GUIControls.size())
    {
        debug_script_error("RestoredSaveInfo::GUIControlCount: index %d out of bounds (%d..%d)", index, 0,
                           info->GetCounts().GUIs);
        return 0;
    }
    return info->GetCounts().GUIControls[index];
}

int SaveInfo_GetInventoryItemCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().InventoryItems;
}

int SaveInfo_GetCursorCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().Cursors;
}

int SaveInfo_GetViewCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().Views;
}

int SaveInfo_GetViewLoopCount(ScriptRestoredSaveInfo *info, int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= info->GetCounts().ViewLoops.size())
    {
        debug_script_error("RestoredSaveInfo::ViewLoopCount: index %d out of bounds (%d..%d)", index, 0,
                           info->GetCounts().Views);
        return 0;
    }
    return info->GetCounts().ViewLoops[index];
}

int SaveInfo_GetViewFrameCount(ScriptRestoredSaveInfo *info, int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= info->GetCounts().ViewFrames.size())
    {
        debug_script_error("RestoredSaveInfo::ViewFrameCount: index %d out of bounds (%d..%d)", index, 0,
                           info->GetCounts().Views);
        return 0;
    }
    return info->GetCounts().ViewFrames[index];
}

int SaveInfo_GetGlobalScriptDataSize(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().GlobalScriptDataSz;
}

int SaveInfo_GetScriptModuleCount(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().ScriptModules;
}

const char *SaveInfo_GetScriptModuleNames(ScriptRestoredSaveInfo *info, int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= info->GetCounts().ScriptModuleDataSz.size())
    {
        debug_script_error("RestoredSaveInfo::ScriptModuleNames: index %d out of bounds (%d..%d)", index, 0,
                           info->GetCounts().ScriptModules);
        return nullptr;
    }
    return CreateNewScriptString(info->GetCounts().ScriptModuleNames[index]);
}

int SaveInfo_GetScriptModuleDataSizes(ScriptRestoredSaveInfo *info, int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= info->GetCounts().ScriptModuleDataSz.size())
    {
        debug_script_error("RestoredSaveInfo::ScriptModuleDataSize: index %d out of bounds (%d..%d)", index, 0,
                           info->GetCounts().ScriptModules);
        return 0;
    }
    return info->GetCounts().ScriptModuleDataSz[index];
}

int SaveInfo_GetRoom(ScriptRestoredSaveInfo *info)
{
    return info->GetCounts().Room;
}
