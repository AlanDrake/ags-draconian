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
#include "game/game_init.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <vector>

#include "data/assetmanager.h"
#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "debug/out.h"
#include "device/mousew32.h"
#include "font/agsfontrenderer.h"
#include "font/fonts.h"
#include "game/audio/audio.h"
#include "game/audio/audio_clip.h"
#include "game/audio_clip_type_def.h"
#include "game/dialog/dialog.h"
#include "game/dialog/display.h"
#include "game/dialog/lipsync.h"
#include "game/dialog/parser.h"
#include "game/dialog/speech.h"
#include "game/dynobj/all_dynamic_classes.h"
#include "game/dynobj/all_script_classes.h"
#include "game/dynobj/script_shader.h"
#include "game/file.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/inventory_item_def.h"
#include "game/render/draw.h"
#include "game/render/overlay.h"
#include "game/render/screen.h"
#include "game/runtime_defines.h"
#include "game/script.h"
#include "game/script_api/exports.h"
#include "game/system.h"
#include "game/translation.h"
#include "game/ui/gui.h"
#include "game/ui/mouse.h"
#include "game/video/video.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/hotspot.h"
#include "game/world/inventory_item.h"
#include "game/world/move_list.h"
#include "game/world/object.h"
#include "game/world/region.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/walk_behind.h"
#include "game/world/walkable_area.h"
#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "gfx/sprite_cache.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "script/dynobj/cc_ags_dynamic_object.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/script_runtime.h"
#include "util/common.h"
#include "util/memory_compat.h"
#include "util/path.h"
#include "util/string_compat.h"
#include "util/string_utils.h"
#include "util/timer.h"

using namespace AGS;
using namespace AGS::Common;
using namespace AGS::Engine;

CCStaticArray StaticHandlesArray;


namespace AGS
{
namespace Engine
{

String GetGameInitErrorText(GameInitErrorType err)
{
    switch (err)
    {
    case kGameInitErr_NoError: return "No error.";
    case kGameInitErr_UnknownDataVersion: return "Unknown game data version";
    case kGameInitErr_NoFonts: return "No fonts specified to be used in this game.";
    case kGameInitErr_EntityInitFail: return "Failed to initialize game entities.";
    case kGameInitErr_PluginNameInvalid: return "Plugin name is invalid.";
    case kGameInitErr_ScriptInitFailed: return "Failed to initialize runtime scripts.";
    }
    return "Unknown error.";
}

// The registration of a game's static script objects with the managed pool (pool: the current game's) by their
// addresses in the game, and their handles in Game::Handles. A game aside registers in its own pool; nothing here
// writes the script system's symbols (ExportGameEntities does, for the engine's game).

// Gives the audio channels' script objects their ids and registers them and the audio clips
void RegisterAudioObjects(Game &game)
{
    for (int i = 0; i < game.CompatGameChannelCount; ++i)
    {
        game.ScAudioChannels[i].id = i;
        ccRegisterPersistentObject(&game.ScAudioChannels[i], &ccDynamicAudio); // add internal ref
    }

    game.Handles.AudioClips.resize(game.AudioClips.size());
    for (size_t i = 0; i < game.AudioClips.size(); ++i)
    {
        // a clip's id is its index in the list (the loader gives it, GameDef::ReadAudioClips)
        game.Handles.AudioClips[i] = ccRegisterPersistentObject(&game.AudioClips[i], &ccDynamicAudioClip);
    }
}

// Registers the characters
static void RegisterCharacters(Game &game)
{
    const GameDef &game_def = game.Def();
    // ensure at least 1 element, we must register buffer
    game.Handles.Characters.resize(std::max(1, game_def.CharacterCount));
    for (int i = 0; i < game_def.CharacterCount; ++i)
        game.Handles.Characters[i] = ccRegisterPersistentObject(&game.Characters[i], &ccDynamicCharacter);
}

// Makes the dialogs' script objects and registers them
static void RegisterDialogs(Game &game)
{
    const GameDef &game_def = game.Def();
    game.ScDialogs.resize(game_def.DialogCount);
    // ensure at least 1 element, we must register buffer
    game.Handles.Dialogs.resize(std::max(1, game_def.DialogCount));

    for (int i = 0; i < game_def.DialogCount; ++i)
    {
        game.ScDialogs[i].id = i;
        game.Handles.Dialogs[i] = ccRegisterPersistentObject(&game.ScDialogs[i], &ccDynamicDialog);
    }
}

// The manager of the script objects of a GUI control type; nullptr for a type that has none
static IScriptObject *GuiControlManager(GUIControlType type)
{
    switch (type)
    {
    case kGUIButton: return &ccDynamicGUIButton;
    case kGUILabel: return &ccDynamicGUILabel;
    case kGUIInvWindow: return &ccDynamicGUIInvWindow;
    case kGUISlider: return &ccDynamicGUISlider;
    case kGUITextBox: return &ccDynamicGUITextBox;
    case kGUIListBox: return &ccDynamicGUIListBox;
    default: return nullptr;
    }
}

// Registers all the controls of all GUIs; their handles are stored in Game::Handles.GuiControls
static void RegisterGuiControls(Game &game)
{
    const GameDef &game_def = game.Def();
    game.Handles.GuiControls.resize(game_def.GuiCount);
    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        auto const &gui = game.Guis[gui_id];
        game.Handles.GuiControls[gui_id] = std::vector<int>();
        game.Handles.GuiControls[gui_id].resize(gui.GetControlCount());
    }

    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        auto const &gui = game.Guis[gui_id];
        for (int ctrl_id = 0; ctrl_id < gui.GetControlCount(); ctrl_id++)
        {
            IScriptObject *manager = GuiControlManager(gui.GetControlType(ctrl_id));
            if (!manager)
                continue;
            game.Handles.GuiControls[gui_id][ctrl_id] =
                ccRegisterPersistentObject(gui.GetControl(ctrl_id), manager); // add ref for engine
        }
    }
}

// Links the GUIs to their controls again, makes the GUIs' script objects and registers them and their controls
static HError RegisterGuis(Game &game)
{
    const GameDef &game_def = game.Def();
    game.ScGuis.resize(game_def.GuiCount);
    // ensure at least 1 element, we must register buffer
    game.Handles.Guis.resize(std::max(1, game_def.GuiCount));

    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        game.ScGuis[gui_id].id = -1;
    }

    GUIRefCollection gui_control_refs(game.GuiButtons, game.GuiInvWindows, game.GuiLabels, game.GuiListBoxes,
                                      game.GuiSliders, game.GuiTextBoxes);
    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        // link controls to their parent guis
        HError err = game.Guis[gui_id].RebuildArray(gui_control_refs);
        if (!err)
            return err;
        game.ScGuis[gui_id].id = gui_id;
        IScriptObject *manager = game.Guis[gui_id].IsTextWindow() ? &ccDynamicTextWindowGUI : &ccDynamicGUI;
        game.Handles.Guis[gui_id] = ccRegisterPersistentObject(&game.ScGuis[gui_id], manager);
    }
    // all the GUIs' controls at once
    RegisterGuiControls(game);

    return HError::None();
}

// Makes the inventory items' script objects and registers them
static void RegisterInvItems(Game &game)
{
    const GameDef &game_def = game.Def();
    game.ScInvItems.resize(game_def.InventoryItemCount);
    // ensure at least 1 element, we must register buffer
    game.Handles.InvItems.resize(std::max<uint16_t>(1, game_def.InventoryItemCount));

    for (int i = 0; i < game_def.InventoryItemCount; ++i)
    {
        game.ScInvItems[i].id = i;
        game.Handles.InvItems[i] = ccRegisterPersistentObject(&game.ScInvItems[i], &ccDynamicInv);
    }
}

// Register any GUI controls that are not present in the managed pool.
// We assume that handle arrays are already created of proper size when the game was loaded,
// so we only need to fill missing elements.
static void RegisterMissingGUIControls(Game &game)
{
    const GameDef &game_def = game.Def();
    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        auto const &gui = game.Guis[gui_id];
        for (int ctrl_id = 0; ctrl_id < gui.GetControlCount(); ctrl_id++)
        {
            IScriptObject *manager = GuiControlManager(gui.GetControlType(ctrl_id));
            if (manager)
            {
                game.Handles.GuiControls[gui_id][ctrl_id] =
                    ccRegisterPersistentObjectIfMissing(gui.GetControl(ctrl_id), manager); // add ref for engine
            }
        }
    }
}

// Registers any persistent script objects that are missing from the managed pool,
// e.g. if restoring a save made before they were added to the game.
// We assume that handle arrays are already created of proper size when the game was loaded,
// so we only need to fill missing elements.
void RegisterMissingManagedObjects(Game &game)
{
    const GameDef &game_def = game.Def();
    for (int i = 0; i < game.CompatGameChannelCount; ++i)
    {
        ccRegisterPersistentObjectIfMissing(&game.ScAudioChannels[i], &ccDynamicAudio);
    }
    for (size_t i = 0; i < game.AudioClips.size(); ++i)
    {
        game.Handles.AudioClips[i] = ccRegisterPersistentObjectIfMissing(&game.AudioClips[i], &ccDynamicAudioClip);
    }
    for (int i = 0; i < game_def.CharacterCount; ++i)
    {
        game.Handles.Characters[i] = ccRegisterPersistentObjectIfMissing(&game.Characters[i], &ccDynamicCharacter);
    }
    for (int i = 0; i < game_def.DialogCount; ++i)
    {
        game.Handles.Dialogs[i] = ccRegisterPersistentObjectIfMissing(&game.ScDialogs[i], &ccDynamicDialog);
    }
    for (int i = 0; i < game_def.InventoryItemCount; ++i)
    {
        game.Handles.InvItems[i] = ccRegisterPersistentObjectIfMissing(&game.ScInvItems[i], &ccDynamicInv);
    }
    for (int i = 0; i < game_def.GuiCount; ++i)
    {
        game.Handles.Guis[i] = ccRegisterPersistentObjectIfMissing(&game.ScGuis[i], &ccDynamicGUI);
    }
    RegisterMissingGUIControls(game);
}

// Gives an array of 'count' room script entities of a given type (hotspots, objects and so on) their ids, registers
// them, and stores their handles in 'static_arr'
template <typename TScriptType>
static void RegisterRoomEntityArray(std::vector<int> &static_arr, TScriptType scr_objs[], size_t count,
                                    AGSCCDynamicObject &mgr)
{
    static_arr.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        scr_objs[i].id = i;
        static_arr[i] = ccRegisterPersistentObject(&scr_objs[i], &mgr);
    }
}

void RegisterRoomEntities(Game &game)
{
    RegisterRoomEntityArray(game.Handles.Hotspots, game.ScHotspots, MAX_ROOM_HOTSPOTS, ccDynamicHotspot);
    RegisterRoomEntityArray(game.Handles.Objects, game.ScObjects, MAX_ROOM_OBJECTS, ccDynamicObject);
    RegisterRoomEntityArray(game.Handles.Regions, game.ScRegions, MAX_ROOM_REGIONS, ccDynamicRegion);
    RegisterRoomEntityArray(game.Handles.WalkableAreas, game.ScWalkableAreas, MAX_WALK_AREAS, ccDynamicWalkarea);
    RegisterRoomEntityArray(game.Handles.WalkBehinds, game.ScWalkBehinds, MAX_WALK_BEHINDS, ccDynamicWalkbehind);
}

// Registers every static script object of the game, in this order: the audio channels and clips, the characters, the
// dialogs, the GUIs (linked to their controls again) and their controls, the inventory items, the room entities
static HError RegisterGameEntities(Game &game)
{
    RegisterAudioObjects(game);
    RegisterCharacters(game);
    RegisterDialogs(game);
    HError err = RegisterGuis(game);
    if (!err)
        return err;
    RegisterInvItems(game);
    RegisterRoomEntities(game);
    return HError::None();
}

HError StartGameEntities(Game &game)
{
    StartFromDefinitions(game);
    // the live GUIs, copied from the definitions, are linked to the live controls; an error here is RegisterGuis's
    GUIRefCollection gui_control_refs(game.GuiButtons, game.GuiInvWindows, game.GuiLabels, game.GuiListBoxes,
                                      game.GuiSliders, game.GuiTextBoxes);
    GUI::RebuildGUI(game.Guis, gui_control_refs);
    HError err = RegisterGameEntities(game);
    if (!err)
        return err;
    setup_player_character(game.PlayerCharacterID);
    return HError::None();
}

// Registers static entity arrays in the script system
static void RegisterStaticArrays(Game &game)
{
    StaticHandlesArray.Create(sizeof(int32_t));

    // Game element arrays
    ccAddExternalScriptObject("character", game.Handles.Characters.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("dialog", game.Handles.Dialogs.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("gui", game.Handles.Guis.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("inventory", game.Handles.InvItems.data(), &StaticHandlesArray);
    // Room element arrays
    ccAddExternalScriptObject("hotspot", game.Handles.Hotspots.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("object", game.Handles.Objects.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("region", game.Handles.Regions.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("walkarea", game.Handles.WalkableAreas.data(), &StaticHandlesArray);
    ccAddExternalScriptObject("walkbehind", game.Handles.WalkBehinds.data(), &StaticHandlesArray);
}

void ExportGameEntities(Game &game)
{
    const GameDef &game_def = game.Def();
    for (size_t i = 0; i < game.AudioClips.size(); ++i)
    {
        if (!game.AudioClips[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(game.AudioClips[i].ScriptName, &game.Handles.AudioClips[i]);
    }
    for (int i = 0; i < game_def.CharacterCount; ++i)
    {
        if (!game.Characters[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(game.Characters[i].ScriptName, &game.Handles.Characters[i]);
    }
    for (int i = 0; i < game_def.DialogCount; ++i)
    {
        if (!game.Dialogs[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(game.Dialogs[i].ScriptName, &game.Handles.Dialogs[i]);
    }
    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        if (!game.Guis[gui_id].GetName().IsEmpty())
            ccAddExternalScriptObjectHandle(game.Guis[gui_id].GetName(), &game.Handles.Guis[gui_id]);
    }
    for (int gui_id = 0; gui_id < game_def.GuiCount; ++gui_id)
    {
        const GUIMain &gui = game.Guis[gui_id];
        for (int ctrl_id = 0; ctrl_id < gui.GetControlCount(); ctrl_id++)
        {
            const GUIControl *control = gui.GetControl(ctrl_id);
            if (GuiControlManager(gui.GetControlType(ctrl_id)) && !control->GetName().IsEmpty())
                ccAddExternalScriptObjectHandle(control->GetName(), &game.Handles.GuiControls[gui_id][ctrl_id]);
        }
    }
    for (int i = 0; i < game_def.InventoryItemCount; ++i)
    {
        if (!game_def.InventoryItemScriptNames[i].IsEmpty())
            ccAddExternalScriptObjectHandle(game_def.InventoryItemScriptNames[i], &game.Handles.InvItems[i]);
    }
    RegisterStaticArrays(game);
    ccAddExternalScriptObjectHandle("player", &game.ScPlayerCharPtr);
}

// Loads all the game fonts, then lets the font module fix them up
void LoadFonts(const GameDef &game_def, GameDataVersion data_ver)
{
    set_gamedata_version(data_ver);

    // Supply eligible palette entries for 8-bit WFN grayscale rendering.
    std::array<bool, 256> wfn_palette_eligible = {};

    for (int i = 0; i < 256; ++i)
        wfn_palette_eligible[i] = (game_def.PaletteUses[i] == PAL_GAMEWIDE);

    set_wfn_palette_eligibility(wfn_palette_eligible);

    for (int i = 0; i < game_def.FontCount; ++i)
    {
        load_game_font(i, game_def.Fonts[i], data_ver);
    }

    // Additional fixups - after all the fonts are registered
    fixup_game_fonts();
}

// TODO: move lipsync dat reading (and writing?) out to a dedicated module.
enum LipsyncDatVersion
{
    // Version 4 had filename as a fixed-size 14-char array (including terminator)
    kLipSyncVersion_321 = 4, // TODO: find out exact version when this format was introduced
    // Version 3060200 has filename as a unlimited null-terminated string
    kLipSyncVersion_362 = 3060200
};

// Reads the speech lip sync data ("syncdata.dat") of the voice pack; leaves lip sync disabled if there is none,
// or if it has an unknown format
void LoadLipsyncData()
{
    Game &game = Game::Current();
    game.LipSync.Lines.clear();
    game.LipSync.NumLines = 0;
    game.LipSync.CurLine = -1;

    // a named voice pack has its files, the sync data included, under the pack's name
    auto speech_sync =
        EngineServices::Current().Assets->OpenAsset(Path::ConcatPaths(get_voice_assetpath(), "syncdata.dat"), "voice");
    if (!speech_sync)
        return;
    // the voice pack has lip sync data
    int lipsync_format = speech_sync->ReadInt32();
    if (lipsync_format < kLipSyncVersion_321 || lipsync_format > kLipSyncVersion_362)
    {
        Debug::Printf(kDbgMsg_Warn, "Unknown speech lip sync format (%d).\nLip sync disabled.", lipsync_format);
        return;
    }

    game.LipSync.NumLines = speech_sync->ReadInt32();
    game.LipSync.Lines.resize(game.LipSync.NumLines);
    for (int line_id = 0; line_id < game.LipSync.NumLines; line_id++)
    {
        game.LipSync.Lines[line_id].numPhonemes = speech_sync->ReadInt16();
        if (lipsync_format < kLipSyncVersion_362)
            game.LipSync.Lines[line_id].filename.ReadCount(speech_sync.get(), 14);
        else
            game.LipSync.Lines[line_id].filename.Read(speech_sync.get());
        game.LipSync.Lines[line_id].endtimeoffs.resize(game.LipSync.Lines[line_id].numPhonemes);
        speech_sync->ReadArrayOfInt32(game.LipSync.Lines[line_id].endtimeoffs.data(),
                                      game.LipSync.Lines[line_id].numPhonemes);
        game.LipSync.Lines[line_id].frame.resize(game.LipSync.Lines[line_id].numPhonemes);
        speech_sync->ReadArrayOfInt16(game.LipSync.Lines[line_id].frame.data(),
                                      game.LipSync.Lines[line_id].numPhonemes);
    }
    Debug::Printf(kDbgMsg_Info, "Lipsync data found and loaded");
}

// Gives a game that starts its main and UI viewports: the game's resolution
static void StartMainViewports(Game &game)
{
    const Rect viewport = RectWH(game.Def().GetGameRes());
    game.Viewports.SetMainViewport(viewport);
    game.Viewports.SetUIViewport(viewport);
}

// Reports the game resolution, sets up the main and UI viewports, the mouse's area and the script system's
// resolution variables from it
void InitGameResolution(Game &game, GameDataVersion /*data_ver*/)
{
    const GameDef &game_def = game.Def();
    const Size game_size = game_def.GetGameRes();
    Debug::Printf(kDbgMsg_Info, "Game native resolution: %d x %d (%d bit)", game_size.Width, game_size.Height,
                  game_def.BytesPerPixel * 8);

    StartMainViewports(game);
    Mouse::UpdateGraphicArea();

    // Assign ScriptSystem's resolution variables
    game.ScSystem.width = game_def.GetGameRes().Width;
    game.ScSystem.height = game_def.GetGameRes().Height;
    game.ScSystem.coldepth = game_def.GetColorDepth();
    game.ScSystem.viewport_width = game.Viewports.GetMainViewport().GetWidth();
    game.ScSystem.viewport_height = game.Viewports.GetMainViewport().GetHeight();
}

// Builds a live list with one element started from each definition (explicit Live(const Def &)): the definition's
// fields copied, the play state as a new element has it
template <typename Live, typename Def>
static void StartEach(std::vector<Live> &live, const std::vector<Def> &defs)
{
    live.clear();
    live.reserve(defs.size());
    for (const Def &def : defs)
        live.emplace_back(def);
}

void StartFromDefinitions(Game &game)
{
    const GameDef &game_def = game.Def();
    // the live characters start from their definitions; the managed pool, scripts and plugins hold their
    // addresses from their registration on (StartGameEntities), so the list is not resized again until unload_game
    StartEach(game.Characters, game_def.Characters);
    StartEach(game.InventoryItems, game_def.InventoryItems);
    game.MouseCursors = game_def.MouseCursors;
    // the audio clips' addresses are registered from RegisterAudioObjects on: not resized until unload_game
    StartEach(game.AudioClips, game_def.AudioClips);
    game.AudioClipTypes = game_def.AudioClipTypes;
    game.Views = game_def.Views;
    StartEach(game.Dialogs, game_def.Dialogs);
    // the GUIs' pointers to their controls are copied as the definition's GUIs hold them: StartGameEntities links the
    // copies to the live controls (GUI::RebuildGUI) before anything else reads them
    game.Guis = game_def.Guis;
    game.GuiButtons = game_def.GuiButtons;
    game.GuiInvWindows = game_def.GuiInvWindows;
    game.GuiLabels = game_def.GuiLabels;
    game.GuiListBoxes = game_def.GuiListBoxes;
    game.GuiSliders = game_def.GuiSliders;
    game.GuiTextBoxes = game_def.GuiTextBoxes;
    // the live table starts with the game file's flags. The sprite cache writes the sizes of the sprite file's sprites
    // into the table attached to it (init_sprite_cache, Game::SetCurrent): if that is this one, they are kept, and so is
    // its size, which is at least the cache's slot count. At the engine's start the cache has no sprite yet (the sprite
    // file is opened by engine_init_sprites).
    std::vector<SpriteInfo> sprite_infos = game_def.SpriteInfos;
    const SpriteCache &sprites = EngineServices::Current().Sprites;
    if (sprites.GetSpriteInfos() == &game.SpriteInfos)
        sprites.CopyAssetInfos(game.SpriteInfos, sprite_infos);
    game.SpriteInfos = std::move(sprite_infos);
    std::copy(std::begin(game_def.Options), std::end(game_def.Options), std::begin(game.Options));
    game.PlayerCharacterID = game_def.PlayerCharacterID;
    game.DialogBulletSprite = game_def.DialogBulletSprite;
    game.InventoryCursorHotspotSprite = game_def.InventoryCursorHotspotSprite;
    game.InventoryCursorHotspotColor = game_def.InventoryCursorHotspotColor;
    game.InventoryCursorHotspotCrossColor = game_def.InventoryCursorHotspotCrossColor;
    game.DefaultLipSyncFrame = game_def.DefaultLipSyncFrame;
}

void StartGameValues(Game &game, const EngineConfig &config, bool debug_mode)
{
    const GameDef &game_def = game.Def();
    // the lists of the custom property values that the script sets during play, one per GUI and per control
    game.Play.GuiProperties.resize(game_def.GuiCount);
    game.Play.GuiControlProperties[kGUIButton].resize(game.GuiButtons.size());
    game.Play.GuiControlProperties[kGUILabel].resize(game.GuiLabels.size());
    game.Play.GuiControlProperties[kGUIInvWindow].resize(game.GuiInvWindows.size());
    game.Play.GuiControlProperties[kGUISlider].resize(game.GuiSliders.size());
    game.Play.GuiControlProperties[kGUITextBox].resize(game.GuiTextBoxes.size());
    game.Play.GuiControlProperties[kGUIListBox].resize(game.GuiListBoxes.size());
    // the members' initializers, given again: unload_game does not reset them, and the tests start a game again in the
    // same object after it
    game.Paused = 0;
    game.IfacePopped = -1;
    game.DisplayedRoom = -10;
    game.Play.FadeEffect = game.Options[OPT_FADETYPE];
    game.Play.StandardGuiTextHeight = get_font_height_outlined(0) + 1;
    if (game_def.GameInfo.count("dev_error_text") > 0)
        game.Play.SetGameErrorText(game_def.GameInfo.at("dev_error_text"));

    // The characters' play state that their definitions and views decide. A new Character has the constants
    // (CharacterState's initializers) but the full-step marker: FullStepX starts at 0 in the characters that the
    // tests build without a start
    for (int i = 0; i < game_def.CharacterCount; i++)
    {
        Character &ch = game.Characters[i];
        ch.ID = i;
        // the blend mode, graphic anchor and offset came with the definitions; the effective values follow from them
        ch.UpdateEffectiveValues();
        ch.IdleTimeLeft = ch.IdleDelay;
        ch.FullStepX = INVALID_X;
        if (ch.View >= 0)
        {
            // set initial loop to 0
            ch.Loop = 0;
            // or to 1 if they don't have up/down frames
            if (game.Views[ch.View].Loops[0].FrameCount < 1)
                ch.Loop = 1;
        }
    }
    // Add all inventory items with "starts with" flag to the player character
    for (int i = 0; i < game_def.InventoryItemCount; i++)
    {
        if (game.InventoryItems[i].Flags & IFLG_STARTWITH)
            game.Characters[game.PlayerCharacterID].set_item_quantity(i, 1);
    }
    // and the characters' inventory lists from what they hold
    FillInventoryLists(game);

    // Copy the value set by the editor: it holds a flag and a delay; the live option keeps the flag, the definition
    // (Def().Options) the value as the game file gives it
    if (game.Options[OPT_GLOBALTALKANIMSPD] >= 0)
    {
        game.Play.GlobalSpeechAnimationDelay = game.Options[OPT_GLOBALTALKANIMSPD];
        game.Options[OPT_GLOBALTALKANIMSPD] = 1;
    }
    else
    {
        game.Play.GlobalSpeechAnimationDelay = -game.Options[OPT_GLOBALTALKANIMSPD] - 1;
        game.Options[OPT_GLOBALTALKANIMSPD] = 0;
    }
    game.Play.DebugMode = game.Options[OPT_DEBUGMODE];
    if (debug_mode)
        game.Play.DebugMode = 1;
    // the behaviour switches before the alignments, which read them
    ApplyBehaviorOptions(game.Play, config);
    // Make the default text alignment to the right with right-to-left text;
    // except speech text, which is centered by default
    if (game.Options[OPT_RIGHTLEFTWRITE])
    {
        game.Play.TextAlignment = kHAlignRight;
        if (game.Play.GetRBSwitches()[kRBO_ApplyDialogOptionTextAlignment])
            game.Play.DialogOptionsTextAlignment = kHAlignRight;
    }
    game.Play.SpeechSkipStyle = user_to_internal_skip_speech((SkipSpeechStyle)game.Options[OPT_NOSKIPTEXT]);
    game.Play.TextShadowColor = GUI::GetStandardColor(16);
    game.Play.TopBarBackColor = GUI::GetStandardColor(8);
    game.Play.TopBarTextColor = GUI::GetStandardColor(16);
    game.Play.TopBarBorderColor = GUI::GetStandardColor(8);
    game.Play.ShowSingleDialogOption = game.Options[OPT_DISPLAYSINGLEDIALOGOPTION];
    game.Play.DialogOptionsHighlightColor = GUI::GetStandardColor(DIALOG_OPTIONS_HIGHLIGHT_COLOR_DEFAULT);
    game.Play.NarratorSpeech = game.PlayerCharacterID;
    game.Play.SpeechTextWindowGui = game.Options[OPT_TWCUSTOM];
    if (game.Play.SpeechTextWindowGui == 0)
        game.Play.SpeechTextWindowGui = -1;
    game.Play.GameName = game_def.Name;
    game.Play.FaceDirectionRatio = game_def.FaceDirectionRatio;
    game.Play.DefaultAudioTypeVolumes.resize(game.AudioClipTypes.size(), -1);
    // the configuration's accessibility options last: they may replace the game's speech skip style
    ApplyAccessibilityOptions(game.Play, config);
}

void SetStartingPalette(Game &game)
{
    const GameDef &game_def = game.Def();
    for (int i = 0; i < 256; i++)
    {
        if (game_def.PaletteUses[i] != PAL_BACKGROUND)
            game.Palette[i] = game_def.DefaultPalette[i];
    }
}

void SetStartingRoomValues(Room &room)
{
    room.ResetPlayState();
    std::fill(std::begin(room.WalkableAreasOn), std::end(room.WalkableAreasOn), 1);
}

HError StartGame(Game &game, const EngineConfig &config, bool debug_mode)
{
    assert(&Game::Current() == &game);
    HError err = StartGameEntities(game);
    if (!err)
        return err;
    StartGameValues(game, config, debug_mode);
    // the values that the translation in use gives a game, which the engine's game took when the translation was loaded
    // (init_translation)
    ApplyTranslation(game);
    StartMainViewports(game);
    ResetGuiState(game);
    game.Viewports.CreatePrimaryViewportAndCamera();
    SetStartingPalette(game);
    SetStartingRoomValues(game.GetRoom());
    return HError::None();
}

void EnterNewGame()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    // a new sequence of random numbers, as at the engine's start (engine_init_game_settings); a restore does not seed
    // the sequence again: a saved seed would give the same numbers after every restore of a save
    srand(static_cast<unsigned>(time(nullptr)));

    // the scripts linked again (the game that ran before was suspended, which unlinked them); the exchange gave their
    // global data the compiled values (ApplyScriptData with the new game's empty image)
    HError err = LinkGlobalScripts();
    if (!err)
        quitprintf("Unable to link the game's scripts for a restart:\n%s", err->FullMessage().GetCStr());
    setup_player_character(game.PlayerCharacterID);

    // what the process takes from the game, which the game that ran before may have changed: the palette on screen, the
    // GUI module's options and the GUIs' metrics, the fonts' render mode, the game speed, the window's title, the mouse's
    // bounds, the audio's master volume
    setpal();
    prepare_gui_runtime(true /* a new game: no dynamic sprite to follow */);
    GUI::Options.ApplyTextDirection = game.Play.GetRBSwitches()[kRBO_ApplyGUITextDirection];
    GUIE::MarkForFontUpdate(-1);
    GUIE::MarkInventoryForUpdate(game.PlayerCharacterID, true);
    adjust_fonts_for_render_mode(game.Options[OPT_ANTIALIASFONTS] != 0);
    set_game_speed(game.Options[OPT_GAMEFPS]);
    services.Platform->SetWindowTitle(game.Play.GameName);
    Mouse::SetMoveLimit(game.Play.MouseBounds);
    const int master_volume = game.Play.AudioMasterVolume;
    game.Play.AudioMasterVolume = -1; // not the volume set, so that System_SetVolume gives it to the audio
    System_SetVolume(master_volume);
    game.Play.ClearIgnoreInput();
    // the error text in the translation in use, which a game started aside does not have yet
    TranslateGameErrorText(game);

    BeginNewGame(false /* the running game's room faded out (LeaveRoomScreen) */);
}

void BeginNewGame(bool fade_out)
{
    Game &game = Game::Current();
    set_room_placeholder();
    set_cursor_mode_with_role(kCursorRole_Walk);
    const auto &screen_sz = game.Def().GetGameRes();
    Mouse::SetPosition(Point(screen_sz.Width / 2, screen_sz.Height / 2));

    set_our_eip(-42);

    // skip ticks to account for initialisation or a restored game.
    skipMissedTicks();

    RunScriptFunctionInModules("game_start");

    set_our_eip(-43);

    set_our_eip(-3);

    // unless a restore asked for in "game_start" loaded a room (RestartGame, with a restart point)
    if (game.DisplayedRoom < 0)
    {
        if (fade_out)
            current_fade_out_effect();
        load_new_room(game.PlayerChar->Room, game.PlayerChar);
    }

    first_room_initialization();
}

void EndGame(Game &game)
{
    bool had_videos = false;
    {
        CurrentGameScope scope(game);
        // the videos before their script objects: the video core stops playing them, and a control invalidates its
        // script object (which then does not stop the video when it is disposed) and leaves its frame's dynamic sprite
        // in the game's set
        had_videos = StopGameVideos(game);
        // the managed objects, disposed as unload_game disposes them (forced: a dynamic sprite's object leaves its
        // sprite in the set, freed below); the script shaders' numbers are then all free
        ccUnregisterAllObjects();
        ScriptShaderProgram::ResetFreeIndexes();
        game.DynamicSpriteSurfaces.clear();
        // the overlays, while the game is the current one: their destructors free their dynamic sprites through the
        // current game and the sprite cache, which are this game's here
        RemoveAllAnimatedOverlays();
        get_overlays().Clear();
        // the dynamic sprites left, from the game's own set and table; the sprite cache, if it is attached to them,
        // forgets their slots (SetDynamicSprites)
        game.DynamicSprites.ForEachSlot(
            [&game](sprkey_t slot, Bitmap *)
            {
                if (static_cast<size_t>(slot) < game.SpriteInfos.size())
                    game.SpriteInfos[slot] = SpriteInfo();
            });
        game.DynamicSprites.Clear();
        SpriteCache &sprites = EngineServices::Current().Sprites;
        if (sprites.GetSpriteInfos() == &game.SpriteInfos)
            sprites.SetDynamicSprites(&game.DynamicSprites);
        // the room it had loaded (a game that ran before a restore keeps it, suspended): its script instance and the
        // walkable areas' copies; the room file's data goes with the Room
        ReleaseRoomResources(game.GetRoom());
    }
    // the video thread, which the running game may still use
    if (had_videos)
        StopIdleVideoCore();
}

HGameInitError InitGameState(const LoadedGameEntities &ents, GameDataVersion data_ver)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    // the entities were loaded into the engine's game (load_game_file)
    assert(&ents.Game == &game_def);
    const ScriptAPIVersion base_api = (ScriptAPIVersion)game_def.Options[OPT_BASESCRIPTAPI];
    const ScriptAPIVersion compat_api = (ScriptAPIVersion)game_def.Options[OPT_SCRIPTCOMPATLEV];
    const char *base_api_name = GetScriptAPIName(base_api);
    const char *compat_api_name = GetScriptAPIName(compat_api);
    Debug::Printf(kDbgMsg_Info, "Requested script API: %s (%d), compat level: %s (%d)",
                  base_api >= 0 && base_api <= kScriptAPI_Current ? base_api_name : "unknown", base_api,
                  compat_api >= 0 && compat_api <= kScriptAPI_Current ? compat_api_name : "unknown", compat_api);
    // If the game was compiled using unsupported version of the script API,
    // we warn about potential incompatibilities but proceed further.
    if (game_def.Options[OPT_BASESCRIPTAPI] > kScriptAPI_Current)
        services.Platform->DisplayAlert(
            "Warning: this game requests a higher version of AGS script API, it may not run correctly or run at all.");

    //
    // 1. Check that the loaded data is valid and compatible with the current
    // engine capabilities.
    //
    if (game_def.FontCount == 0)
        return new GameInitError(kGameInitErr_NoFonts);

    //
    // 2. Allocate and init game objects
    //
    // The sprite cache's slots and the GUI module's context come first: linking the GUIs measures their controls'
    // sprites (StartGameEntities), and the start keeps the size of the table attached to the cache
    // (StartFromDefinitions)
    services.Sprites.EnlargeTo(ents.SpriteCount - 1);
    GUI::Context.GameColorDepth = game_def.GetColorDepth();
    GUI::Context.Spriteset = &services.Sprites;
    // The steps of StartGame, with the engine's own between them. What changes during play starts from the definitions,
    // the GUIs are linked to the live controls, the static script objects are registered, then exported to the script
    // system (once: the engine's game keeps the addresses of its handles)
    HError err = StartGameEntities(game);
    if (!err)
        return new GameInitError(err, kGameInitErr_EntityInitFail);
    ExportGameEntities(game);
    LoadFonts(game_def, data_ver);
    LoadLipsyncData();

    //
    // 3. Initialize certain runtime variables
    //
    // The game's starting values: after the fonts, whose height one of them takes. The palette and the room's values
    // are not among them: engine_init_game_settings gives them (see there).
    StartGameValues(game, services.Config, (services.Debug.Flags & DBG_DEBUGMODE) != 0);

    String svg_suffix;
    if (game_def.SaveGameFileExtension[0] != 0)
        svg_suffix.Format(".%s", game_def.SaveGameFileExtension);
    set_save_game_suffix(svg_suffix);

    SetGameTextLanguage(game_def.GameTextLanguage);
    SetBaseTextParser(CreateTextParser(game_def.ParserDictionary.get(), true, services.TextLocaleName));
    SetTranslationTextParser(CreateTextParser(game_def.ParserDictionary.get(), true, services.TextLocaleName));

    //
    // 4. Initialize runtime state of certain game objects
    //
    InitGameResolution(game, data_ver);
    prepare_gui_runtime(true /* startup */);
    calculate_reserved_channel_count();
    // Default viewport and camera, draw data, etc, should be created when resolution is set
    game.Viewports.CreatePrimaryViewportAndCamera();
    init_game_drawdata();

    //
    // 5. Register engine API exports
    // NOTE: we must do this before plugin start, because some plugins may
    // require access to script API at initialization time.
    //
    InitScriptExec();
    setup_script_exports(base_api, compat_api);

    //
    // 6. Start up plugins
    //
    pl_register_plugins(ents.PluginInfos, !services.Config.Override.NoPlugins);
    pl_startup_plugins();

    //
    // 7. Create script modules and link the scripts
    // NOTE: we must do this after plugins, because some plugins may export
    // script symbols too.
    //

    std::vector<ccScript *> script_modules;
    for (const auto &script : game_def.ScriptModules)
        script_modules.push_back(script.get());
    err = CreateRuntimeScripts(game_def.GlobalScript.get(), script_modules, game_def.ScriptModuleNames,
                               game_def.DialogScript.get());
    if (!err)
        return new GameInitError(err, kGameInitErr_ScriptInitFailed);
    err = LinkGlobalScripts();
    if (!err)
        return new GameInitError(err, kGameInitErr_ScriptInitFailed);

    // the GUIs follow the game's text direction switch (StartGameValues)
    GUI::Options.ApplyTextDirection = game.Play.GetRBSwitches()[kRBO_ApplyGUITextDirection];

    // Optionally dump joint RTTI into the log
    if (services.LogScriptRTTI && RuntimeScript::GetJointRTTI())
    {
        Debug::Printf(PrintRTTI(RuntimeScript::GetJointRTTI()->AsConstRTTI()));
    }

    return HGameInitError::None();
}

void ApplyAccessibilityOptions(GameState &play, const EngineConfig &setup)
{
    if (setup.Access.SpeechSkipStyle != kSkipSpeechNone)
    {
        play.SpeechSkipStyle = user_to_internal_skip_speech(setup.Access.SpeechSkipStyle);
    }
    if (setup.Access.TextSkipStyle != kSkipSpeechNone)
    {
        play.SkipDisplay = setup.Access.TextSkipStyle;
    }
    if (setup.Access.TextReadSpeed > 0)
    {
        play.TextReadingSpeed = setup.Access.TextReadSpeed;
        play.MinimumTextDisplayTimeMs = Math::Clamp((int)(1000 * (15.f / setup.Access.TextReadSpeed)), 1000, 3000);
    }
    if (setup.Access.SpeechMode != kSpeech_None)
    {
        play.SpeechVoiceMode = setup.Access.SpeechMode;
    }
    if (setup.Access.AlwaysWaitForText)
    {
        play.AlwaysWaitForSpeechText = true;
    }
}

void ApplyBehaviorOptions(GameState &play, const EngineConfig &setup)
{
    // First designate the default behavior settings: games older than 3.6.3 had them off, which this
    // engine does not load any more, and 3.99+ data has them all on
    // TODO: the four switches start on and the overrides below only turn switches on, so they are always
    // on; remove the switches together with the old-behavior code that tests them
    std::array<bool, kNum_RBS> behavior_switches = {false};
    behavior_switches[kRBO_SmoothWalkTransition] = true;
    behavior_switches[kRBO_ApplyGUITextDirection] = true;
    behavior_switches[kRBO_ApplyDialogOptionTextAlignment] = true;
    behavior_switches[kRBO_NoTextPropertyAutoTranslate] = true;

    // Now apply overrides from config, *BUT* these only enable disabled options,
    // and never disable enabled ones (because that might break or "downgrade" modern games).
    for (size_t i = 0; i < kNum_RBS; ++i)
    {
        behavior_switches[i] |= setup.BehaviorOverrides[i];
    }
    play.SetRBSwitches(behavior_switches);
}

void PrintBehaviorOptions(const GameState &play)
{
    // Runtime Behavior Switches
    {
        Debug::Printf("Runtime behavior switches:");
        const auto &rbs_values = play.GetRBSwitches();
        for (size_t i = kRBS_Dummy + 1; i < kNum_RBS; ++i)
        {
            assert(kRBSwitchNames[i] != nullptr);
            Debug::Printf("\t%s = %d", kRBSwitchNames[i], static_cast<int>(rbs_values[i]));
        }
    }
}

} // namespace Engine
} // namespace AGS
