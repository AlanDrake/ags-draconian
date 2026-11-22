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
// The legacy save format: the reader of the components that the engines before the save revisions wrote
// (SavegameVersion, PLAN.md 5.12). It writes nothing. A component whose bytes a block of bytes of the revisions holds
// (the dynamic sprites and surfaces, the scripts' data, the managed pool, the RTTI, the plugins' data, the GUI) is read
// by that block's reader and prescan (savegame_blocks.cpp; SavegameBlocks::FindByteBlock). The reader never gains a
// field.
//
//=============================================================================
#include "game/save/savegame_components.h"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#include "debug/out.h"
#include "game/audio/audio_clip.h"
#include "game/audio_clip_type_def.h"
#include "game/character_def.h"
#include "game/common_defines.h"
#include "game/dialog/dialog.h"
#include "game/dialog_def.h"
#include "game/dynobj/cc_serializer.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/inventory_item_def.h"
#include "game/main_game_file.h"
#include "game/mouse_cursor_def.h"
#include "game/render/draw.h"
#include "game/render/dynamic_sprite.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/save/savegame_internal.h"
#include "game/script.h"
#include "game/system.h"
#include "game/ui/animating_gui_button.h"
#include "game/ui/button.h"
#include "game/ui/gui.h"
#include "game/ui/mouse.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "game/world/move_list.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "gfx/bitmap.h"
#include "gfx/gfx_def.h"
#include "gfx/sprite_cache.h"
#include "gui/guibutton.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "gui/guilistbox.h"
#include "gui/guimain.h"
#include "gui/guislider.h"
#include "gui/guitextbox.h"
#include "media/audio/audio_system.h"
#include "platform/base/engine_services.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/common.h"
#include "util/geometry.h"
#include "util/memory_compat.h"
#include "util/string_utils.h"

using namespace AGS;
using namespace AGS::Common;

// Set to 1 to print each component's offsets and sizes while reading and writing
#define DEBUG_SAVECOMPONENTS (0)

//-----------------------------------------------------------------------------
//
// The save format of the game records that Common defines; the records do not
// know it.
//
//-----------------------------------------------------------------------------

// Inventory items' save format
enum InvitemSvgVersion
{
    kInvitemSvgVersion_Initial = 0,
    kInvitemSvgVersion_36304 = 3060304, // hotspot
    kInvitemSvgVersion_36314 = 3060314, // hotspot align
    kInvitemSvgVersion_Current = kInvitemSvgVersion_36314
};

// Dialog topics' save format
enum DialogTopicSvgVersion
{
    kDialogTopicSvgVer_Initial = 0,
    kDialogTopicSvgVer_363 = 3060304,   // new save format
    kDialogTopicSvgVer_40008 = 4000008, // custom properties
    kDialogTopicSvgVer_40026 = 4000026, // sync with kDialogTopicSvgVer_363
};

// Mouse cursors' save format; 0 (initial) is no longer read
enum CursorSvgVersion
{
    kCursorSvgVersion_36016 = 1, // animation delay
};

namespace
{

// What a save holds for a character that the character does not have any more
struct CharacterLegacyFields
{
    Point ViewOffset;
};

void ReadCharacterDef(Character &ch, Stream *in, CharacterLegacyFields &old_fields, CharacterSvgVersion save_ver)
{
    ch.NormalView = in->ReadInt32();
    ch.SpeechView = in->ReadInt32();
    ch.View = in->ReadInt32();
    ch.Room = in->ReadInt32();
    ch.PreviousRoom = in->ReadInt32();
    ch.X = in->ReadInt32();
    ch.Y = in->ReadInt32();
    ch.AnimWait = in->ReadInt32();
    ch.Flags = in->ReadInt32();
    in->ReadInt16(); // legacy following
    in->ReadInt16(); // legacy followinginfo
    ch.IdleView = in->ReadInt32();
    ch.IdleDelay = in->ReadInt16();
    ch.IdleTimeLeft = in->ReadInt16();
    ch.Opacity = in->ReadInt16();
    ch.Baseline = in->ReadInt16();
    ch.ActiveInventory = in->ReadInt32();
    ch.SpeechColor = in->ReadInt32();
    ch.ThinkView = in->ReadInt32();
    ch.BlinkView = in->ReadInt16();
    ch.BlinkInterval = in->ReadInt16();
    ch.BlinkTimer = in->ReadInt16();
    ch.BlinkFrame = in->ReadInt16();
    ch.WalkSpeedY = in->ReadInt16();
    old_fields.ViewOffset.Y = in->ReadInt16(); // legacy 16-bit view offset
    ch.Z = in->ReadInt32();
    ch.WalkWait = in->ReadInt32();
    ch.SpeechAnimationDelay = in->ReadInt16();
    ch.IdleAnimationDelay = in->ReadInt16();
    ch.BlockingWidth = in->ReadInt16();
    ch.BlockingHeight = in->ReadInt16();
    ch.ID = in->ReadInt32();
    old_fields.ViewOffset.X = in->ReadInt16(); // legacy 16-bit view offset
    ch.WalkWaitCounter = in->ReadInt16();
    ch.Loop = in->ReadInt16();
    ch.Frame = in->ReadInt16();
    // The stored 0 means no move list. If kNoMoveList ever takes another value, this is where a stored id is converted
    ch.MoveListID = in->ReadInt16();
    in->ReadInt16(); // legacy animating
    ch.WalkSpeedX = in->ReadInt16();
    ch.AnimationDelay = in->ReadInt16();
    // the save holds every item the character has: an item it holds before the read (one it starts the game with, or
    // had when the restore began) and the save does not list is one it had lost
    ch.InventoryQuantity.clear();
    if (save_ver < kCharSvgVersion_400_33)
    {
        int16_t legacy_invq[LEGACY_MAX_INV];
        in->ReadArrayOfInt16(legacy_invq, LEGACY_MAX_INV);
        for (int i = 0; i < LEGACY_MAX_INV; ++i)
            if (legacy_invq[i] > 0)
                ch.InventoryQuantity[i] = legacy_invq[i];
    }
    else
    {
        int invitems = in->ReadInt32();
        for (int i = 0; i < invitems; ++i)
        {
            int itemid = in->ReadInt32();
            int itemq = in->ReadInt32();
            ch.InventoryQuantity[itemid] = itemq;
        }
    }
    in->ReadInt16(); // actx__
    in->ReadInt16(); // acty__

    if (save_ver < kCharSvgVersion_400_03)
    { // Fixed-size name and scriptname
        ch.Name.ReadCount(in, LEGACY_MAX_CHAR_NAME_LEN);
        in->Seek(LEGACY_MAX_SCRIPT_NAME_LEN); // skip legacy scriptname
                                              // (don't overwrite static data from save!)
    }
    else
    {
        ch.Name = StrUtil::ReadString(in);
    }

    if (save_ver >= kCharSvgVersion_400_03)
    {
        in->ReadInt8(); // [OBSOLETE] old enabled + visible flag
    }
    else
    {
        uint8_t on = in->ReadInt8(); // old enabled + visible flag
        // Only treat "on" as visible and make characters from old saves all enabled
        ch.Flags |= CHF_ENABLED | (CHF_VISIBLE)*on;
    }

    if (save_ver >= kCharSvgVersion_400_26)
    {
        ch.BlockingX = in->ReadInt16();
        ch.BlockingY = in->ReadInt16();
    }
    else
    {
        ch.BlockingX = 0;
        ch.BlockingY = 0;
    }
}

void ReadInventoryItemDef(InventoryItem &item, Stream *in, InvitemSvgVersion svg_ver)
{
    item.Name = StrUtil::ReadString(in);
    item.Sprite = in->ReadInt32();
    item.CursorSprite = in->ReadInt32();
    if (svg_ver >= kInvitemSvgVersion_36304)
    {
        item.CursorHotspotX = in->ReadInt16();
        item.CursorHotspotY = in->ReadInt16();
    }

    if (svg_ver < kInvitemSvgVersion_36304)
    {
        item.CursorHotspotAlignment =
            ((item.CursorHotspotX == 0) && (item.CursorHotspotY == 0)) ? kAlignMiddleCenter : kAlignTopLeft;
    }
    else
    {
        item.CursorHotspotAlignment = kAlignTopLeft;
    }

    if (svg_ver >= kInvitemSvgVersion_36314)
    {
        item.CursorHotspotAlignment = static_cast<FrameAlignment>(in->ReadInt32());
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
    }
}

void ReadMouseCursor(MouseCursor &cursor, Stream *in)
{
    cursor.Sprite = in->ReadInt32();
    cursor.HotspotX = static_cast<int16_t>(in->ReadInt32());
    cursor.HotspotY = static_cast<int16_t>(in->ReadInt32());
    cursor.View = static_cast<int16_t>(in->ReadInt32());
    cursor.Flags = static_cast<int8_t>(in->ReadInt32());
    cursor.AnimationDelay = in->ReadInt32();
}

// A save holds an option's text only while the script has changed it (DFLG_TEXTSET, Dialog.SetOptionText); without the
// flag the option gets def_text, the definition's
void ReadDialogOption(DialogOption &opt, const String &def_text, Stream *in)
{
    opt.Text = StrUtil::ReadString(in);
    opt.Flags = in->ReadInt32();
    if ((opt.Flags & DFLG_TEXTSET) == 0)
        opt.Text = def_text;
}

// Reads the options of a dialog into topic; def is the dialog's definition, whose options give the text of those that
// the save holds no text for (none for a dialog that the game does not have)
void ReadDialogTopic(Dialog &topic, const DialogDef *def, Stream *in, DialogTopicSvgVersion svg_ver,
                     uint32_t *read_opt_count)
{
    if ((svg_ver <= kDialogTopicSvgVer_Initial) || (svg_ver == kDialogTopicSvgVer_40008))
    {
        uint32_t opt_idx = 0;
        for (; opt_idx < LEGACY_MAXTOPICOPTIONS && opt_idx < topic.Options.size(); ++opt_idx)
            topic.Options[opt_idx].Flags = in->ReadInt32();
        // skip if there's any mismatched count (?)
        for (; opt_idx < LEGACY_MAXTOPICOPTIONS; ++opt_idx)
            in->ReadInt32();

        if (read_opt_count)
            *read_opt_count = std::min<uint32_t>(topic.Options.size(), LEGACY_MAXTOPICOPTIONS);
    }
    else
    {
        uint32_t option_records = in->ReadInt32();
        uint32_t opt_idx = 0;
        for (opt_idx = 0; opt_idx < option_records && opt_idx < topic.Options.size(); ++opt_idx)
        {
            const bool has_def = def && opt_idx < def->Options.size();
            ReadDialogOption(topic.Options[opt_idx], has_def ? def->Options[opt_idx].Text : String(), in);
        }
        // skip if there's any mismatched count (?)
        DialogOption dummy;
        for (; opt_idx < option_records; ++opt_idx)
            ReadDialogOption(dummy, String(), in);

        if (read_opt_count)
            *read_opt_count = option_records;
    }
}

void ReadAudioClipType(AudioClipType &type, Stream *in)
{
    type.VolumeReductionWhileSpeechPlaying = in->ReadInt32();
    type.CrossfadeSpeed = in->ReadInt32();
}

void ReadGameSetupStruct(Game &setup, Stream *in, GameStateSvgVersion svg_ver)
{
    const GameDef &game_def = setup.Def();
    // the game's live options and values (the definition, Game::Def(), is not written); the options that a script
    // cannot set (GameDef::GetRestrictedOptions) describe the game file and the engine reads them as the game has them,
    // so they keep the game's values whatever the save holds
    int saved_options[OPT_HIGHESTOPTION_321 + 1];
    in->ReadArrayOfInt32(saved_options, OPT_HIGHESTOPTION_321 + 1);
    const auto restricted_opts = GameDef::GetRestrictedOptions();
    for (int opt = 0; opt <= OPT_HIGHESTOPTION_321; ++opt)
    {
        if (std::find(restricted_opts.begin(), restricted_opts.end(), opt) == restricted_opts.end())
            setup.Options[opt] = saved_options[opt];
    }
    setup.Options[OPT_LIPSYNCTEXT] = in->ReadInt32();
    setup.PlayerCharacterID = in->ReadInt32();
    setup.DialogBulletSprite = in->ReadInt32();
    // legacy uint16 values of a inv cursor hotdot and cross colors
    setup.InventoryCursorHotspotColor = RemapFromLegacyColourNumber(game_def, in->ReadInt16());
    setup.InventoryCursorHotspotCrossColor = RemapFromLegacyColourNumber(game_def, in->ReadInt16());
    setup.InventoryCursorHotspotSprite = in->ReadInt32();
    setup.DefaultLipSyncFrame = in->ReadInt32();
    if (svg_ver >= kGSSvgVersion_400_27)
    {
        setup.InventoryCursorHotspotColor = in->ReadInt32();
        setup.InventoryCursorHotspotCrossColor = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
    }
}

} // namespace

namespace AGS
{
namespace Engine
{

namespace SavegameComponents
{

//-----------------------------------------------------------------------------
//
// Helper functions of the legacy reader only; the tags, the content assertions and the readers of the blocks of bytes,
// which it uses too, are in savegame_blocks.cpp (savegame_internal.h).
//
//-----------------------------------------------------------------------------

// Tag used to mark the beginning of a save component list
const String ComponentListTag = "Components";

// Asserts that the read data range does not exceed engine capabilities
inline bool AssertCompatRange(HSaveError &err, int value, int min_value, int max_value, const char *content_name)
{
    if (value < min_value || value > max_value)
    {
        err = new SavegameError(kSvgErr_IncompatibleEngine,
                                "Restore game error: incompatible %s (id: %d, range: %d - %d).", content_name, value,
                                min_value, max_value);
        return false;
    }
    return true;
}

//-----------------------------------------------------------------------------
//
// Save components readers.
//
//-----------------------------------------------------------------------------

HSaveError ReadGameInfo(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                        RestoredData &r_data)
{
    // We don't overwrite current game's info, but read this into RestoredData,
    // in case they want to check it in "validate_restored_save"
    StrUtil::ReadStringMap(r_data.DataCounts.GameInfo, in);
    return HSaveError::None();
}

HSaveError PrescanGameInfo(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                           RestoredData &r_data)
{
    StrUtil::ReadStringMap(r_data.DataCounts.GameInfo, in);
    return HSaveError::None();
}

void ReadCameraState(GameStateSvgVersion svg_ver, RestoredData &r_data, Stream *in)
{
    RestoredData::CameraData cam;
    cam.ID = r_data.Cameras.size();
    cam.Flags = in->ReadInt32();
    cam.Left = in->ReadInt32();
    cam.Top = in->ReadInt32();
    cam.Width = in->ReadInt32();
    cam.Height = in->ReadInt32();
    if (svg_ver >= kGSSvgVersion_400_18)
    {
        cam.ShaderID = in->ReadInt32();
        cam.ShaderHandle = in->ReadInt32();
        cam.Rotation = in->ReadFloat32();
        in->ReadInt32(); // reserved
    }
    if (svg_ver >= kGSSvgVersion_400_29)
    {
        float pivotx = in->ReadFloat32();
        float pivoty = in->ReadFloat32();
        int pivot_offx = in->ReadInt32();
        int pivot_offy = in->ReadInt32();
        cam.Pivot = Pointf(pivotx, pivoty);
        cam.PivotOffset = Point(pivot_offx, pivot_offy);
    }
    r_data.Cameras.push_back(cam);
}

void ReadViewportState(GameStateSvgVersion svg_ver, RestoredData &r_data, Stream *in)
{
    RestoredData::ViewportData view;
    view.ID = r_data.Viewports.size();
    view.Flags = in->ReadInt32();
    view.Left = in->ReadInt32();
    view.Top = in->ReadInt32();
    view.Width = in->ReadInt32();
    view.Height = in->ReadInt32();
    view.ZOrder = in->ReadInt32();
    view.CamID = in->ReadInt32();
    if (svg_ver >= kGSSvgVersion_400_18)
    {
        view.ShaderID = in->ReadInt32();
        view.ShaderHandle = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
    }
    r_data.Viewports.push_back(view);
}

HSaveError ReadGameState(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                         RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    GameStateSvgVersion svg_ver = (GameStateSvgVersion)cmp_ver;
    // Game base
    ReadGameSetupStruct(game, in, svg_ver);
    // Game palette
    in->ReadArray(game.Palette, sizeof(RGB), 256);

    // Game state
    game.Play.ReadFromSavegame(in, game.LoadedDataVersion, svg_ver, r_data);

    // Other dynamic values
    r_data.FPS = in->ReadInt32();
    r_data.LoopCounter = static_cast<uint32_t>(in->ReadInt32());
    r_data.HasLoopCounter = true;
    game.IfacePopped = in->ReadInt32();
    game.Paused = in->ReadInt32();
    // Mouse cursor state
    r_data.CursorMode = in->ReadInt32();
    r_data.CursorID = in->ReadInt32();
    game.MouseOnIface = in->ReadInt32();

    // Viewports and cameras
    {
        int viewcam_flags = in->ReadInt32();
        game.Viewports.SetAutoRoomViewport((viewcam_flags & kSvgGameAutoRoomView) != 0);
        // TODO: we create viewport and camera objects here because they are
        // required for the managed pool deserialization, but read actual
        // data into temp structs because we need to apply it after active
        // room is loaded.
        // See comments to RestoredData struct for further details.
        int cam_count = in->ReadInt32();
        for (int i = 0; i < cam_count; ++i)
        {
            game.Viewports.CreateRoomCamera();
            ReadCameraState(svg_ver, r_data, in);
        }
        int view_count = in->ReadInt32();
        for (int i = 0; i < view_count; ++i)
        {
            game.Viewports.CreateRoomViewport();
            ReadViewportState(svg_ver, r_data, in);
        }
    }
    return err;
}

// Savegame data format for Audio state
enum AudioSvgVersion
{
    // 0 initial, 1 (3.5.0.26) source position settings: no longer read
    kAudioSvgVersion_36009 = 2,       // up number of channels
    kAudioSvgVersion_36130 = 3060130, // playback state
    kAudioSvgVersion_36215 = 3060215, // clips referenced by filename
    kAudioSvgVersion_36303 = 3060303, // explicit audio type
};

HSaveError ReadAudio(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/, RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    // Game content assertion
    const uint32_t audiocliptype_read = in->ReadInt32();
    if (!AssertGameContent(err, audiocliptype_read, game.AudioClipTypes.size(), "Audio Clip Types", r_data.Result,
                           r_data.DataCounts.AudioClipTypes))
        return err;

    const int total_channels = in->ReadInt8();
    const int max_game_channels = in->ReadInt8();
    in->ReadInt16(); // reserved 2 bytes
    if (!AssertCompatLimit(err, total_channels, TOTAL_AUDIO_CHANNELS, "System Audio Channels") ||
        !AssertCompatLimit(err, max_game_channels, MAX_GAME_CHANNELS, "Game Audio Channels"))
    {
        return err;
    }

    // Audio types
    for (uint32_t i = 0; i < audiocliptype_read; ++i)
    {
        ReadAudioClipType(game.AudioClipTypes[i], in);
        game.Play.DefaultAudioTypeVolumes[i] = in->ReadInt32();
    }

    // Active playbacks and crossfade
    for (int i = 0; i < total_channels; ++i)
    {
        RestoredData::ChannelInfo &chan_info = r_data.AudioChans[i];
        chan_info.Pos = 0;
        chan_info.ClipID = in->ReadInt32();
        // a clip the game does not have would fail the restore once the restored game is entered (RestoreAudio)
        if ((chan_info.ClipID >= 0) && (static_cast<size_t>(chan_info.ClipID) >= game.AudioClips.size()))
            return new SavegameError(kSvgErr_GameContentAssertion, "Invalid audio clip index: %d (clip count: %zu).",
                                     chan_info.ClipID, game.AudioClips.size());

        if (cmp_ver >= kAudioSvgVersion_36215)
        {
            chan_info.FileName = StrUtil::ReadString(in);
            chan_info.BundlingType = in->ReadInt8();
        }

        if (chan_info.ClipID >= 0 || !chan_info.FileName.IsEmpty())
        {
            chan_info.Pos = in->ReadInt32();
            if (chan_info.Pos < 0)
                chan_info.Pos = 0;
            chan_info.Priority = in->ReadInt32();
            chan_info.Repeat = in->ReadInt32();
            chan_info.Vol = in->ReadInt32();
            in->ReadInt32(); // was redundant data
            chan_info.VolAsPercent = in->ReadInt32();
            chan_info.Pan = in->ReadInt32();
            chan_info.Speed = in->ReadInt32();
            chan_info.XSource = in->ReadInt32();
            chan_info.YSource = in->ReadInt32();
            chan_info.MaxDist = in->ReadInt32();
            if (cmp_ver >= kAudioSvgVersion_36130)
            {
                chan_info.Flags = in->ReadInt32();
                int audio_type = in->ReadInt32();
                in->ReadInt32(); // reserved
                in->ReadInt32();

                // Because 0 is also a valid audiotype index, check the save version explicitly
                chan_info.AudioType = (cmp_ver >= kAudioSvgVersion_36303) ? audio_type : AUDIOTYPE_UNDEFINED;
            }
        }
    }
    in->ReadInt32(); // DEPRECATED: legacy crossfade params
    in->ReadInt32();
    in->ReadInt32();
    in->ReadInt32();
    in->ReadInt32(); // DEPRECATED current_music_type

    // Skip legacy Ambient sounds
    // NOTE: six ints per game channel, kept in the save format and ignored when reading
    for (int i = 0; i < max_game_channels; ++i)
    {
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
    }
    return err;
}

HSaveError PrescanAudio(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                        RestoredData &r_data)
{
    HSaveError err;
    const uint32_t audiocliptype_read = in->ReadInt32();
    if (!AssertGameContent(err, audiocliptype_read, Game::Current().AudioClipTypes.size(), "Audio Clip Types",
                           r_data.Result, r_data.DataCounts.AudioClipTypes))
        return err;

    const int total_channels = in->ReadInt8();
    const int max_game_channels = in->ReadInt8();
    if (!AssertCompatLimit(err, total_channels, TOTAL_AUDIO_CHANNELS, "System Audio Channels") ||
        !AssertCompatLimit(err, max_game_channels, MAX_GAME_CHANNELS, "Game Audio Channels"))
    {
        return err;
    }
    return HSaveError::None();
}

HSaveError ReadCharacters(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                          RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    const uint32_t characters_read = in->ReadInt32();
    if (!AssertGameContent(err, characters_read, game.Def().CharacterCount, "Characters", r_data.Result,
                           r_data.DataCounts.Characters))
        return err;

    const CharacterSvgVersion svg_ver = static_cast<CharacterSvgVersion>(cmp_ver);
    for (uint32_t i = 0; i < characters_read; ++i)
    {
        auto &ch = game.Characters[i];
        // TODO: this is ugly reading old fields like that, might either join Read methods in one, or drop old format at some point
        CharacterLegacyFields old_fields;
        ReadCharacterDef(ch, in, old_fields, svg_ver);
        ch.ViewOffset = old_fields.ViewOffset;
        ch.ReadFromSavegame(in, svg_ver);
        Properties::ReadValues(ch.PropertyOverrides, in);

        // Upgrade legacy turning mask
        if (svg_ver < kCharSvgVersion_400_16)
        {
            int turns = (ch.MoveListID % LEGACY_CHAR_TURNING_BACKWARDS) / LEGACY_CHAR_TURNING_AROUND;
            bool turn_ccw = ch.MoveListID % LEGACY_CHAR_TURNING_BACKWARDS;
            if (turns > 0)
            {
                ch.SetTurning(true, turn_ccw, turns);
            }
            ch.MoveListID = ch.MoveListID % LEGACY_CHAR_TURNING_AROUND;
        }

        // Upgrade legacy transparency, tint and light ranges
        if (svg_ver < kCharSvgVersion_400_34)
        {
            ch.Opacity = static_cast<int16_t>(GfxDef::LegacyTrans255ToAlpha255(ch.Opacity));
            if (ch.has_explicit_tint())
            {
                ch.TintLevel = static_cast<short>(GfxDef::Value100ToValue255(ch.TintLevel));
                ch.TintLight = static_cast<short>(GfxDef::Value250ToValue255(ch.TintLight));
            }
            else if (ch.has_explicit_light())
            {
                ch.TintLight = static_cast<short>(GfxDef::Value100ToValue255(ch.TintLight));
            }
        }
    }
    return err;
}

HSaveError PrescanCharacters(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                             RestoredData &r_data)
{
    HSaveError err;
    const uint32_t characters_read = in->ReadInt32();
    if (!AssertGameContent(err, characters_read, Game::Current().Def().CharacterCount, "Characters", r_data.Result,
                           r_data.DataCounts.Characters))
        return err;
    return HSaveError::None();
}

HSaveError ReadDialogs(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                       RestoredData &r_data)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    HSaveError err;
    const uint32_t dialogs_read = in->ReadInt32();
    if (!AssertGameContent(err, dialogs_read, game_def.DialogCount, "Dialogs", r_data.Result,
                           r_data.DataCounts.Dialogs))
        return err;

    const DialogTopicSvgVersion svg_ver = static_cast<DialogTopicSvgVersion>(cmp_ver);
    r_data.DataCounts.DialogOptions.resize(dialogs_read);
    for (uint32_t i = 0; i < dialogs_read; ++i)
    {
        uint32_t read_opt_count = 0;
        const DialogDef *def = i < game_def.Dialogs.size() ? &game_def.Dialogs[i] : nullptr;
        ReadDialogTopic(game.Dialogs[i], def, in, svg_ver, &read_opt_count);
        if (!AssertGameObjectContent(err, read_opt_count, game.Dialogs[i].Options.size(), "Options", "Dialog", i,
                                     r_data.Result, r_data.DataCounts.DialogOptions[i]))
            return err;
        if (cmp_ver >= kDialogTopicSvgVer_40008)
            Properties::ReadValues(game.Dialogs[i].PropertyOverrides, in);
    }
    return err;
}

HSaveError PrescanDialogs(Stream *in, int32_t cmp_ver, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                          RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    const uint32_t dialogs_read = in->ReadInt32();
    if (!AssertGameContent(err, dialogs_read, game.Def().DialogCount, "Dialogs", r_data.Result,
                           r_data.DataCounts.Dialogs))
        return err;

    r_data.DataCounts.DialogOptions.resize(dialogs_read);
    Dialog dummy;
    for (uint32_t i = 0; i < dialogs_read; ++i)
    {
        uint32_t read_opt_count = 0;
        ReadDialogTopic(dummy, nullptr, in, static_cast<DialogTopicSvgVersion>(cmp_ver), &read_opt_count);
        if (!AssertGameObjectContent(err, read_opt_count, game.Dialogs[i].Options.size(), "Options", "Dialog", i,
                                     r_data.Result, r_data.DataCounts.DialogOptions[i]))
            return err;
    }
    return HSaveError::None();
}

HSaveError ReadInventory(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                         RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    const uint32_t invitems_read = in->ReadInt32();
    if (!AssertGameContent(err, invitems_read, game.Def().InventoryItemCount, "Inventory Items", r_data.Result,
                           r_data.DataCounts.InventoryItems))
        return err;
    for (uint32_t i = 0; i < invitems_read; ++i)
    {
        ReadInventoryItemDef(game.InventoryItems[i], in, static_cast<InvitemSvgVersion>(cmp_ver));
        Properties::ReadValues(game.InventoryItems[i].PropertyOverrides, in);
    }
    return err;
}

HSaveError PrescanInventory(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                            RestoredData &r_data)
{
    HSaveError err;
    const uint32_t invitems_read = in->ReadInt32();
    if (!AssertGameContent(err, invitems_read, Game::Current().Def().InventoryItemCount, "Inventory Items",
                           r_data.Result, r_data.DataCounts.InventoryItems))
        return err;
    return HSaveError::None();
}

HSaveError ReadMouseCursors(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                            RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    const uint32_t cursors_read = in->ReadInt32();
    if (!AssertGameContent(err, cursors_read, game.Def().MouseCursorCount, "Mouse Cursors", r_data.Result,
                           r_data.DataCounts.Cursors))
        return err;
    for (uint32_t i = 0; i < cursors_read; ++i)
    {
        ReadMouseCursor(game.MouseCursors[i], in);
    }
    return err;
}

HSaveError PrescanMouseCursors(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                               RestoredData &r_data)
{
    HSaveError err;
    const uint32_t cursors_read = in->ReadInt32();
    if (!AssertGameContent(err, cursors_read, Game::Current().Def().MouseCursorCount, "Mouse Cursors", r_data.Result,
                           r_data.DataCounts.Cursors))
        return err;
    return HSaveError::None();
}

enum ViewSvgVersion
{
    kViewSvgVersion_Initial = 0,
    kViewSvgVersion_4000018 = 4000018, // view frame offsets
    kViewSvgVersion_4000024 = 4000024, // view frame events
};

HSaveError ReadViews(Stream *in, int32_t cmp_ver, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                     RestoredData &r_data)
{
    Game &game = Game::Current();
    HSaveError err;
    const uint32_t views_read = in->ReadInt32();
    if (!AssertGameContent(err, views_read, game.Def().ViewCount, "Views", r_data.Result, r_data.DataCounts.Views))
        return err;

    r_data.DataCounts.ViewLoops.resize(views_read);
    r_data.DataCounts.ViewFrames.resize(views_read);
    for (uint32_t view = 0; view < views_read; ++view)
    {
        const uint32_t loops_read = in->ReadInt32();
        if (!AssertGameObjectContent(err, loops_read, game.Views[view].LoopCount, "Loops", "View", view, r_data.Result,
                                     r_data.DataCounts.ViewLoops[view]))
            return err;

        for (uint32_t loop = 0; loop < loops_read; ++loop)
        {
            const uint32_t frames_read = in->ReadInt32();
            if (!AssertGameObjectContent2(err, frames_read, game.Views[view].Loops[loop].FrameCount, "Frame", "View",
                                          view, "Loop", loop, r_data.Result, r_data.DataCounts.Dummy))
                return err;

            r_data.DataCounts.ViewFrames[view] += frames_read;
            for (uint32_t frame = 0; frame < frames_read; ++frame)
            {
                auto &vf = game.Views[view].Loops[loop].Frames[frame];
                vf.LinkedAudio = in->ReadInt32();
                vf.Sprite = in->ReadInt32();

                if (cmp_ver >= kViewSvgVersion_4000018)
                {
                    vf.Flags = (SpriteTransformFlags)in->ReadInt32();
                    vf.Delay = in->ReadInt16();
                    vf.OffsetX = in->ReadInt16();
                    vf.OffsetY = in->ReadInt16();
                }
            }

            if (cmp_ver >= kViewSvgVersion_4000024)
            {
                for (uint32_t frame = 0; frame < frames_read; ++frame)
                {
                    game.Views[view].Loops[loop].Frames[frame].EventName = StrUtil::ReadCStr(in);
                }
            }
        }
    }
    return err;
}

HSaveError PrescanViews(Stream *in, int32_t cmp_ver, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                        RestoredData &r_data)
{
    Game &game = Game::Current();
    // a frame as ReadViews reads it: sound and pic, then flags, speed and offsets since kViewSvgVersion_4000018
    const soff_t frame_size = (cmp_ver >= kViewSvgVersion_4000018)
                                  ? sizeof(int32_t) * 2 + sizeof(int32_t) + sizeof(int16_t) * 3
                                  : sizeof(int32_t) * 2;
    HSaveError err;
    const uint32_t views_read = in->ReadInt32();
    if (!AssertGameContent(err, views_read, game.Def().ViewCount, "Views", r_data.Result, r_data.DataCounts.Views))
        return err;

    r_data.DataCounts.ViewLoops.resize(views_read);
    r_data.DataCounts.ViewFrames.resize(views_read);
    for (uint32_t view = 0; view < views_read; ++view)
    {
        const uint32_t loops_read = in->ReadInt32();
        if (!AssertGameObjectContent(err, loops_read, game.Views[view].LoopCount, "Loops", "View", view, r_data.Result,
                                     r_data.DataCounts.ViewLoops[view]))
            return err;

        for (uint32_t loop = 0; loop < loops_read; ++loop)
        {
            const uint32_t frames_read = in->ReadInt32();
            if (!AssertGameObjectContent2(err, frames_read, game.Views[view].Loops[loop].FrameCount, "Frame", "View",
                                          view, "Loop", loop, r_data.Result, r_data.DataCounts.Dummy))
                return err;

            r_data.DataCounts.ViewFrames[view] += frames_read;
            in->Seek(frames_read * frame_size);
            // the frames' event names follow each loop's frames since kViewSvgVersion_4000024
            if (cmp_ver >= kViewSvgVersion_4000024)
            {
                for (uint32_t frame = 0; frame < frames_read; ++frame)
                    StrUtil::ReadCStr(in);
            }
        }
    }
    return HSaveError::None();
}

HSaveError ReadOverlays(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                        RestoredData & /*r_data*/)
{
    // Remember that overlay indexes may be non-sequential
    // the vector may be resized during read
    uint32_t over_count = static_cast<uint32_t>(in->ReadInt32());
    std::vector<ScreenOverlay> overs;
    std::vector<bool> used_ids;
    overs.reserve(over_count); // reserve minimal size
    used_ids.reserve(over_count);
    for (size_t i = 0; i < over_count; ++i)
    {
        ScreenOverlay over;
        over.ReadFromSavegame(in, cmp_ver);
        if (over.GetID() < 0)
            continue; // safety abort
        auto type = over.GetID();
        if (static_cast<size_t>(type) >= overs.size())
        {
            overs.resize(type + 1);
            used_ids.resize(type + 1);
        }
        overs[type] = std::move(over);
        used_ids[type] = true;
    }

    auto &overlays = get_overlays();
    overlays.Set(std::move(overs), used_ids);
    return HSaveError::None();
}

HSaveError ReadAnimOverlays(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                            RestoredData &r_data)
{
    uint32_t over_count = static_cast<uint32_t>(in->ReadInt32());
    for (size_t i = 0; i < over_count; ++i)
    {
        AnimatedOverlay over;
        over.ReadFromSavegame(in, cmp_ver);
        if (over.GetOverID() < 0)
            continue; // safety abort
        AddAnimatedOverlay(std::move(over));
    }
    return HSaveError::None();
}

HSaveError ReadRoomStates(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                          RestoredData & /*r_data*/)
{
    HSaveError err;
    int roomstat_count = in->ReadInt32();
    for (; roomstat_count > 0; --roomstat_count)
    {
        int id = in->ReadInt32();
        // If id == -1, then the player has not been there yet (or room state was reset)
        if (id != -1)
        {
            if (!AssertCompatRange(err, id, 0, MAX_ROOMS - 1, "room index"))
            {
                return err;
            }
            if (!AssertFormatTagStrict(in, err, "RoomState", String::FromFormat("Room %d", id), true))
            {
                return err;
            }
            RoomState *roomstat = GetRoomState(id);
            roomstat->ReadFromSavegame(in, (RoomStatSvgVersion)cmp_ver);
            if (!AssertFormatTagStrict(in, err, "RoomState", String::FromFormat("Room %d", id), false))
            {
                return err;
            }
        }
    }
    return HSaveError::None();
}

HSaveError ReadThisRoom(Stream *in, int32_t cmp_ver, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                        RestoredData &r_data)
{
    HSaveError err;
    r_data.Room = in->ReadInt32();
    r_data.DataCounts.Room = r_data.Room;
    if (r_data.Room < 0)
        return HSaveError::None();

    // modified room backgrounds
    uint8_t bg_count = MAX_ROOM_BGFRAMES_321;
    if (cmp_ver >= kRoomStatSvgVersion_40033)
    {
        bg_count = static_cast<uint8_t>(in->ReadInt8());
    }
    r_data.RoomBkgScene.resize(bg_count);
    for (uint8_t i = 0; i < bg_count; ++i)
    {
        bool is_modified = in->ReadBool();
        if (is_modified)
            r_data.RoomBkgScene[i].reset(ReadBitmap(in, false /* not compressed (expect component is compressed) */));
    }
    if (in->ReadBool())
        SkipBitmap(in, false /* not compressed (expect component is compressed) */); //[DEPRECATED]

    // modified room masks
    if (cmp_ver >= kRoomStatSvgVersion_40024)
    {
        for (int i = 0; i < kNumRoomAreaTypes; ++i)
        {
            bool is_modified = in->ReadBool();
            if (is_modified)
                r_data.RoomMask[i].reset(ReadBitmap(in, false /* not compressed (expect component is compressed) */));
        }
    }

    // room region state
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        r_data.RoomLightLevels[i] = in->ReadInt32();
        r_data.RoomTintLevels[i] = in->ReadInt32();
        if (cmp_ver < kRoomStatSvgVersion_40034)
        {
            int light = r_data.RoomLightLevels[i];
            RoomRegionDef::UpgradeLegacyLight(light, r_data.RoomTintLevels[i]);
            r_data.RoomLightLevels[i] = static_cast<short>(light);
        }
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        r_data.RoomZoomLevels1[i] = in->ReadInt32();
        r_data.RoomZoomLevels2[i] = in->ReadInt32();
    }

    in->ReadInt32(); // [DEPRECATED]

    // read room.TempState, in case they saved in temporary room
    if (!in->ReadBool())
        Room::Current().TempState.ReadFromSavegame(in, (RoomStatSvgVersion)cmp_ver);

    return HSaveError::None();
}

HSaveError PrescanThisRoom(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                           RestoredData &r_data)
{
    r_data.DataCounts.Room = in->ReadInt32();
    return HSaveError::None();
}

HSaveError ReadMoveLists(Stream *in, int32_t cmp_ver, soff_t cmp_size, const PreservedParams & /*pp*/,
                         RestoredData &r_data)
{
    HSaveError err;
    uint32_t movelist_count = in->ReadInt32();
    for (uint32_t i = 0; i < movelist_count; ++i)
    {
        MoveList move_list;
        err = move_list.ReadFromSavegame(in, cmp_ver);
        if (!err)
            return err;
        // The slot index is the id the entities store (0 and -1 there mean none, and slot 0 is an empty list). If
        // kNoMoveList ever takes another value, this is where a stored id is converted
        add_movelist(std::move(move_list), i);
    }
    return err;
}

HSaveError PrescanMoveLists(Stream *in, int32_t /*cmp_ver*/, soff_t /*cmp_size*/, const PreservedParams & /*pp*/,
                            RestoredData &r_data)
{
    return HSaveError::None();
}


// Description of a supported game state serialization component
struct ComponentHandler
{
    String Name;                // internal component's ID
    int32_t Version;            // the last version: the highest one the reader takes
    int32_t LowestVersion;      // lowest supported version that the engine can read
    SaveCmpSelection Selection; // flag mask corresponding to this component
    // Null for a component whose bytes a block of bytes holds: its reader and prescan are the block's
    // (SavegameBlocks::FindByteBlock, GenerateHandlersMap)
    HSaveError (*Unserialize)(Stream *, int32_t cmp_ver, soff_t cmp_size, const PreservedParams &, RestoredData &);
    HSaveError (*Prescan)(Stream *, int32_t cmp_ver, soff_t cmp_size, const PreservedParams &, RestoredData &);
};

// Array of supported components
ComponentHandler ComponentHandlers[] = {
    // NOTE: the new format values should now be defined as AGS version
    // at which a change was introduced, represented as NN,NN,NN,NN.
    // The lowest version is the one written by the first 4.0 format (kSvgVersion_400) or a later one.
    {"Game Info", 0, 0,
     kSaveCmp_GameState, // consider this is a part of game state
     ReadGameInfo, PrescanGameInfo},
    {"Game State", kGSSvgVersion_Current, kGSSvgVersion_400, kSaveCmp_GameState, ReadGameState, nullptr},
    {"Audio", kAudioSvgVersion_36303, kAudioSvgVersion_36009, kSaveCmp_Audio, ReadAudio, PrescanAudio},
    {"Characters", kCharSvgVersion_Current, kCharSvgVersion_400, kSaveCmp_Characters, ReadCharacters,
     PrescanCharacters},
    {"Dialogs", kDialogTopicSvgVer_40026, kDialogTopicSvgVer_Initial, kSaveCmp_Dialogs, ReadDialogs, PrescanDialogs},
    {"GUI", kGuiSvgVersion_Current, kGuiSvgVersion_400, kSaveCmp_GUI, nullptr, nullptr},
    {"Inventory Items", kInvitemSvgVersion_Current, kInvitemSvgVersion_Initial, kSaveCmp_InvItems, ReadInventory,
     PrescanInventory},
    {"Mouse Cursors", kCursorSvgVersion_36016, kCursorSvgVersion_36016, kSaveCmp_Cursors, ReadMouseCursors,
     PrescanMouseCursors},
    {"Views", kViewSvgVersion_4000024, kViewSvgVersion_Initial, kSaveCmp_Views, ReadViews, PrescanViews},
    {"Dynamic Sprites", 0, 0, kSaveCmp_DynamicSprites, nullptr, nullptr},
    // Alternate "Dynamic Sprites" handler in case only object-owned sprites are serialized
    {"Dynamic Sprites", 0, 0, kSaveCmp_ObjectSprites, nullptr, nullptr},
    {"Overlays", kOverSvgVersion_Current, kOverSvgVersion_400, kSaveCmp_Overlays, ReadOverlays, nullptr},
    {"AnimatedOverlays", kAnimOverSvgVersion_40024, kAnimOverSvgVersion_40024, kSaveCmp_Overlays, ReadAnimOverlays,
     nullptr},
    {"Dynamic Surfaces", 0, 0,
     kSaveCmp_DynamicSprites, // share flag with "Dynamic Sprites"
     nullptr, nullptr},
    {"Script Modules", kScriptModulesSvgVersion_36200, kScriptModulesSvgVersion_Initial, kSaveCmp_Scripts, nullptr,
     nullptr},
    {"Room States", kRoomStatSvgVersion_Current, kRoomStatSvgVersion_40003, kSaveCmp_Rooms, ReadRoomStates, nullptr},
    {"Loaded Room State",
     kRoomStatSvgVersion_Current, // must correspond to "Room States"
     kRoomStatSvgVersion_40003, kSaveCmp_ThisRoom, ReadThisRoom, PrescanThisRoom},
    {"Move Lists", kMoveSvgVersion_40020, kMoveSvgVersion_400,
     (SaveCmpSelection)(kSaveCmp_Characters | kSaveCmp_ThisRoom), // must go along with characters and room objects
     ReadMoveLists, PrescanMoveLists},
    {"Managed Pool", kManagedPoolSvgVersion_400, kManagedPoolSvgVersion_400,
     kSaveCmp_Scripts, // must go along with scripts
     nullptr, nullptr},
    {"RTTI", kRTTISvgVer_400_22, kRTTISvgVer_Initial,
     kSaveCmp_Scripts, // must go along with scripts
     nullptr, nullptr},
    {"Plugin Data", kPluginSvgVersion_36115, kPluginSvgVersion_Initial, kSaveCmp_Plugins, nullptr, nullptr},
    {nullptr, 0, 0, kSaveCmp_None, nullptr, nullptr} // end of array
};


typedef std::multimap<String, ComponentHandler> HandlersMap;
void GenerateHandlersMap(HandlersMap &map)
{
    map.clear();
    for (int i = 0; !ComponentHandlers[i].Name.IsEmpty(); ++i)
    {
        ComponentHandler handler = ComponentHandlers[i];
        if (!handler.Unserialize)
        {
            const ByteBlockReader bytes = SavegameBlocks::FindByteBlock(handler.Name, handler.Selection);
            handler.Unserialize = bytes.Read;
            handler.Prescan = bytes.Prescan;
        }
        map.insert(std::make_pair(handler.Name, handler));
    }
}

// A helper struct to pass to (de)serialization handlers
struct SvgCmpReadHelper
{
    SavegameVersion Version; // general savegame version
    // Flag mask, instructing which components to read (others shall be skipped)
    SaveCmpSelection ComponentSelection = kSaveCmp_All;
    const PreservedParams &PP; // previous game state kept for reference
    RestoredData &RData;       // temporary storage for loaded data, that
                               // will be applied after loading is done
    // The map of serialization handlers, one per supported component type ID
    HandlersMap Handlers;

    SvgCmpReadHelper(SavegameVersion svg_version, SaveCmpSelection select_cmp, const PreservedParams &pp,
                     RestoredData &r_data)
        : Version(svg_version),
          ComponentSelection(select_cmp),
          PP(pp),
          RData(r_data)
    {
    }
};

enum ComponentFlags
{
    kSvgCmp_Deflate = 0x0001 // compress using Deflate algorithm
};

// The basic information about deserialized component, used for debugging purposes
struct ComponentInfo
{
    String Name;                        // internal component's ID
    uint32_t TagOffset = 0;             // offset at which an opening tag is located [not serialized]
    uint32_t HeaderSize = 0;            // component header size (meta data)
    uint32_t Flags = 0;                 // ComponentFlags
    int32_t Version = -1;               // data format version
    uint32_t DataOffset = 0;            // offset at which component data begins [not serialized]
    uint32_t DataSize = 0u;             // expected size of component data
    uint32_t UncompressedDataSize = 0u; // uncompressed data size
    uint32_t Checksum = 0u;             // checksum of the uncompressed data (only if compressed)

    ComponentInfo() = default;
};

HSaveError ReadComponent(Stream *in, SvgCmpReadHelper &hlp, ComponentInfo &info)
{
    const bool has_fileformat = hlp.Version >= kSvgVersion_400_18;

    // Read component info
    info = ComponentInfo();
    info.TagOffset = in->GetPosition();
    if (!ReadFormatTag(in, info.Name, true))
        return new SavegameError(kSvgErr_ComponentOpeningTagFormat);
    if (has_fileformat)
    {
        info.HeaderSize = in->ReadInt32();
        info.Flags = in->ReadInt32();
        info.Version = in->ReadInt32();
        info.DataSize = in->ReadInt32();
        info.UncompressedDataSize = in->ReadInt32();
        info.Checksum = in->ReadInt32();
    }
    else
    {
        info.Version = in->ReadInt32();
        info.DataSize = in->ReadInt32();
        in->ReadInt32(); // reserved
    }
    // Assume that component data begins right after the header
    info.DataOffset = in->GetPosition();

    // Find component's handler(s)
    const ComponentHandler *handler = nullptr;
    auto it_hdr = hlp.Handlers.equal_range(info.Name);
    const bool found_any = it_hdr.first != it_hdr.second;
    if (!found_any)
        return new SavegameError(kSvgErr_UnsupportedComponent);

    // Find any first handler, that is not disabled by ComponentSelection
    for (auto it = it_hdr.first; handler == nullptr && it != it_hdr.second; ++it)
    {
        if ((it->second.Selection & hlp.ComponentSelection) != 0)
        {
            handler = &it->second;
        }
    }

    const bool prescan = (hlp.RData.Result.RestoreFlags & kSaveRestore_Prescan) != 0;
    // no handler when the component is left out of the selection: its data is skipped below
    auto pfn_read = handler ? (prescan ? handler->Prescan : handler->Unserialize) : nullptr;

    // If a handler is chosen, and has Unserialize method, then try reading the data
    if (handler && pfn_read)
    {
#if (DEBUG_SAVECOMPONENTS)
        Debug::Printf("Save: ReadComponent: %s: data begins at: %u", handler->Name.GetCStr(), info.DataOffset);
        Debug::Printf("Save: ReadComponent: %s: data size: %zu", handler->Name.GetCStr(), info.DataSize);
        Debug::Printf("Save: ReadComponent: %s: uncompressed size: %zu", handler->Name.GetCStr(),
                      info.UncompressedDataSize);
#endif

        if (info.Version > handler->Version || info.Version < handler->LowestVersion)
            return new SavegameError(kSvgErr_UnsupportedComponentVersion, "Saved version: %d, supported: %d - %d",
                                     info.Version, handler->LowestVersion, handler->Version);

        HSaveError err = ReadFramedData(in, info.DataOffset, info.DataSize, info.UncompressedDataSize,
                                        (info.Flags & kSvgCmp_Deflate) != 0, prescan, [&](Stream *data, soff_t size)
                                        { return pfn_read(data, info.Version, size, hlp.PP, hlp.RData); });
        if (!err)
            return err;
    }
    // Else, skip the data
    else
    {
        in->Seek(info.DataSize);
        // Test that we have reached an expected position in stream
        if (in->GetPosition() - info.DataOffset != info.DataSize)
            return new SavegameError(kSvgErr_ComponentSizeMismatch, "Expected: %jd, actual: %jd",
                                     static_cast<intmax_t>(info.DataSize),
                                     static_cast<intmax_t>(in->GetPosition() - info.DataOffset));
    }

    if (!AssertFormatTag(in, info.Name, false))
        return new SavegameError(kSvgErr_ComponentClosingTagFormat);
    return HSaveError::None();
}

HSaveError ReadAllImpl(Stream *in, SavegameVersion svg_version, SaveCmpSelection select_cmp, const PreservedParams &pp,
                       RestoredData &r_data)
{
    // Prepare a helper struct we will be passing to the block reading proc
    SvgCmpReadHelper hlp(svg_version, select_cmp, pp, r_data);
    GenerateHandlersMap(hlp.Handlers);

    size_t idx = 0;
    if (!AssertFormatTag(in, ComponentListTag, true))
        return new SavegameError(kSvgErr_ComponentListOpeningTagFormat);
    do
    {
        // Look out for the end of the component list:
        // this is the only way how this function ends with success
        soff_t off = in->GetPosition();
        if (AssertFormatTag(in, ComponentListTag, false))
            return HSaveError::None();
        // If the list's end was not detected, then seek back and continue reading
        in->Seek(off, kSeekBegin);

        ComponentInfo info;
        HSaveError err = ReadComponent(in, hlp, info);
        if (!err)
        {
            return new SavegameError(err, kSvgErr_ComponentUnserialization, "(#%zu) %s, version %i, at offset %u.", idx,
                                     info.Name.IsEmpty() ? "unknown" : info.Name.GetCStr(), info.Version,
                                     info.TagOffset);
        }
        idx++;
    } while (!in->EOS());
    return new SavegameError(kSvgErr_ComponentListClosingTagMissing);
}

HSaveError ReadAll(Stream *in, SavegameVersion svg_version, SaveCmpSelection select_cmp, const PreservedParams &pp,
                   RestoredData &r_data)
{
    return ReadAllImpl(in, svg_version, select_cmp, pp, r_data);
}

HSaveError PrescanAll(Stream *in, SavegameVersion svg_version, SaveCmpSelection select_cmp, const PreservedParams &pp,
                      RestoredData &r_data)
{
    r_data.Result.RestoreFlags = (SaveRestorationFlags)(r_data.Result.RestoreFlags | kSaveRestore_Prescan);
    return ReadAllImpl(in, svg_version, select_cmp, pp, r_data);
}

} // namespace SavegameComponents
} // namespace Engine
} // namespace AGS
