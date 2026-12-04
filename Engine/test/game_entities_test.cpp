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
// The plain entities of a game against their definitions: inventory items,
// mouse cursors, view frames, dialog options, audio types, audio clips, the game
// options and the game's values that a script changes. Every script function
// that writes one of them during play, read back through its getter; the audio
// clip's script handle; the save round trip of every saved field of the view
// frames and of the inventory items, and of every field of the items, cursors,
// views, dialogs and audio types by their definitions' field
// tables (the saved ones restored, the others the definition's), and of the items' and the dialogs' play state by
// theirs; the fix-up that the start makes (StartGameValues; the loader's are
// Common's GameLoader tests), and the whole game state, the characters, the
// options and the palette that the start leaves, field by field, the game state
// against a new GameState; a second Game started on the same definition while
// the first runs; the values a
// started game has, which are its definition's; ViewFrame.YOffset, which gave
// the x offset; the sprite table, which the sprite cache writes in the game's live
// copy (sizes, dynamic sprites, deleted sprites, flags), with Game::IsSpriteValid.
// The GUIs and their controls: a script setter of the GUI and of each type of
// control, the save round trip and the unload, against the live copies and the
// definitions; the live GUIs' links to the live controls.
// The custom properties of the characters, inventory items, dialogs, audio clips,
// GUIs and GUI controls through their script functions: the value set during
// play, else the definition's, else the schema's default; the save round trip,
// the restore and the unload; the bytes a save holds for them. Three script
// variables of the game state (game.disable_antialiasing,
// game.disable_dialog_parser, game.no_multiloop_repeat) and what they switch;
// the wait's skip type and the voice speech checks of the game state.
// Two games of one definition: a game started aside (StartGame, CurrentGameScope)
// leaves the current one as it was and has a room, a managed pool and dynamic
// sprites of its own; a save read into a game aside gives the game that wrote it;
// a game aside is ended (EndGame) without freeing the current game's sprites;
// ExchangeContents gives each game the other's contents, in every group of its
// members, and keeps the addresses that the engine exports; the scripts' global
// data goes between the script instances and the other game's image.
// PLAN.md 5.10's pins, per type and as they are: the Run...Interaction dispatch
// of a character, a room object, a hotspot and an inventory item, and
// RunRegionInteraction, with scripts whose functions record what runs
// (RecordingScripts); a character's tint, light, scaling, audio speed, blocking
// rectangle, view animation and move along a path; a button's view animation
// and flip; a GUI's and a control's scale.
// The game is made by hand, in a Game (with its Room) and an EngineServices of
// the fixture's own: no game file is read.
//
// Not tested: InitGameState (it loads fonts, plugins and scripts, and draws:
// the fixture starts the game with the parts of it that run without them, see
// StartGame); a cursor mode's view that has frames (Mouse.ChangeModeView then
// makes textures of the frames, which needs a graphics driver: the cursors use a
// view without frames); the option commands of a dialog script (they need a
// compiled dialog script); the marker that the inventory cursor draws on its
// image (it needs the sprite's image); a custom property name that the schema
// does not have, or a text property read as a number (the engine quits the game:
// get_property_desc calls quitprintf, which ends the process); the dialog parser
// shown when game.disable_dialog_parser is 0 (the options are then shown, a
// blocking loop that needs a graphics driver and input); the video controls of
// a game in ExchangeContents and EndGame (making one opens the video core); that
// a game aside deletes no driver's shader instance (it needs a graphics driver);
// the plugins' data given after the exchange (no plugin runs here).
// A game aside sends the draw module no sprite notification. The restore: a
// truncated save leaves the running game as it was; the values that no component
// holds keep the running game's; the components that the restore does not take
// keep the running game's state; the plugins' data is kept as bytes while the
// save is read.
// A whole game, every saved field of its tables changed, through a save of every block that a
// game without scripts has.
// The script names of the characters, inventory items, dialogs and mouse cursors that a save
// holds, which a restore and a prescan check against the game's definition.
// The "GUI" block: the GUIs and controls that differ from a new game's, their script names, the
// numbers that index something checked while read, the button animations.
// The blocks of the room states, the loaded room, the move lists and the overlays, every saved
// field through a save; the rooms' script names that a save holds, checked against the room files'
// at a restore (with a reader of the test's), and the engine's reader of a room file's names on a
// room file written to a directory of the test's.
//
//=============================================================================
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#include "data/assetmanager.h"
#include "game/anim_flow.h"
#include "game/audio/audio_clip.h"
#include "game/audio_clip_def.h"
#include "game/audio_clip_type_def.h"
#include "game/customproperties.h"
#include "game/dialog/dialog.h"
#include "game/dialog/lipsync.h"
#include "game/dialog_def.h"
#include "game/dynobj/cc_audio_clip.h"
#include "game/dynobj/cc_region.h"
#include "game/dynobj/cc_walk_behind.h"
#include "game/dynobj/cc_walkable_area.h"
#include "game/dynobj/script_dynamic_sprite.h"
#include "game/dynobj/script_game.h"
#include "game/dynobj/script_objects.h"
#include "game/dynobj/script_shader.h"
#include "game/dynobj/script_view_frame.h"
#include "game/event.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_init.h"
#include "game/game_state.h"
#include "game/game_struct_defines.h"
#include "game/inventory_item_def.h"
#include "game/mouse_cursor_def.h"
#include "game/render/draw.h"
#include "game/render/dynamic_sprite.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/render/viewport.h"
#include "game/room_def.h"
#include "game/room_file.h"
#include "game/runtime_defines.h"
#include "game/save/savegame.h"
#include "game/save/savegame_blocks.h"
#include "game/save/savegame_internal.h"
#include "game/script.h"
#include "game/ui/animating_gui_button.h"
#include "game/ui/button.h"
#include "game/ui/gui.h"
#include "game/ui/gui_control.h"
#include "game/ui/inv_window.h"
#include "game/ui/label.h"
#include "game/ui/list_box.h"
#include "game/ui/mouse.h"
#include "game/ui/slider.h"
#include "game/ui/text_box.h"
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
#include "game/world/room_state.h"
#include "game/world/view_frame.h"
#include "game/world/walkable_area.h"
#include "gfx/bitmap.h"
#include "gfx/bitmapdata.h"
#include "gfx/gfx_def.h"
#include "gfx/sprite_cache.h"
#include "gtest/gtest.h"
#include "gui/guibutton.h"
#include "gui/guicontrol.h"
#include "gui/guidefines.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "gui/guilistbox.h"
#include "gui/guimain.h"
#include "gui/guiobject.h"
#include "gui/guislider.h"
#include "gui/guitextbox.h"
#include "main/engine.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_defines.h"
#include "platform/base/engine_services.h"
#include "script/cc_common.h"
#include "script/cc_reflect.h"
#include "script/cc_script.h"
#include "script/cs_compiler.h"
#include "script/dynobj/cc_script_object.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/managed_object_pool.h"
#include "script/dynobj/script_user_object.h"
#include "script/runtimescript.h"
#include "script/script_runtime.h"
#include "script/scriptexecutor.h"
#include "script/systemimports.h"
#include "test_game.h"
#include "util/directory.h"
#include "util/field_table.h"
#include "util/file.h"
#include "util/geometry.h"
#include "util/memorystream.h"
#include "util/path.h"
#include "util/stream.h"
#include "util/string.h"
#include "util/string_types.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace AGS
{
namespace Engine
{
// game_init.cpp: gives the audio channels' script objects their ids and registers them and the audio clips with the
// managed pool, at their elements' addresses. Part of StartGameEntities; no header declares it.
void RegisterAudioObjects(Game &game);
// game_init.cpp: registers the script objects of the room entities (hotspots, objects, regions, walkable areas,
// walk-behinds) of the game with the managed pool and keeps their handles in its Handles. Part of StartGameEntities;
// no header declares it.
void RegisterRoomEntities(Game &game);
// savegame.cpp: computes the derived fields of the restored game's characters, as EnterRestoredGame does once the
// restored game is the running one; no header declares it.
void UpdateRestoredCharacters(Game &game);
} // namespace Engine
} // namespace AGS

namespace
{

// The sayChosenOption argument of Dialog.DisplayOptions that never says the option (SAYCHOSEN_NO in dialog.cpp)
const int kSayChosenNever = 3;
// The sprite file of StartWithSpriteFile: sprites 0..9, 16x16 32-bit, but kMissingSprite; the game file gives
// kKeepDepthSprite and kMissingSprite a flag (SPF_KEEPDEPTH)
const int kFileSpriteCount = 10;
const int kFileSpriteSize = 16;
const int kKeepDepthSprite = 3;
const int kMissingSprite = 5;
// The byte offsets of three variables of the script's "game" object (CCScriptGame, script_game.cpp)
const int kNoMultiLoopRepeatOffset = 72 * sizeof(int32_t);
const int kDisableAntialiasingOffset = 97 * sizeof(int32_t);
const int kDisableDialogParserOffset = 102 * sizeof(int32_t);

// The sprite file of StartWithSpriteFile, made in memory
std::vector<uint8_t> MakeSpriteFile()
{
    std::vector<uint8_t> file;
    std::vector<SpriteInfo> infos;
    SpriteCache source(infos, SpriteCache::Callbacks());
    for (int i = 0; i < kFileSpriteCount; ++i)
    {
        if (i != kMissingSprite)
            source.SetSprite(i, std::make_unique<Bitmap>(kFileSpriteSize, kFileSpriteSize, 32));
    }
    SpriteFileIndex index;
    HError err = source.SaveToFile(std::make_unique<Stream>(std::make_unique<VectorStream>(file, kStream_Write)), 0,
                                   kSprCompress_None, index);
    EXPECT_TRUE(err) << err->FullMessage().GetCStr();
    return file;
}

// The two sprite tables hold the same sizes and flags
void ExpectSameSpriteInfos(const std::vector<SpriteInfo> &expected, const std::vector<SpriteInfo> &actual)
{
    ASSERT_EQ(expected.size(), actual.size());
    for (size_t i = 0; i < expected.size(); ++i)
    {
        SCOPED_TRACE(testing::Message() << "sprite " << i);
        EXPECT_EQ(expected[i].Width, actual[i].Width);
        EXPECT_EQ(expected[i].Height, actual[i].Height);
        EXPECT_EQ(expected[i].ColorDepth, actual[i].ColorDepth);
        EXPECT_EQ(expected[i].Flags, actual[i].Flags);
    }
}

ScriptInvItem ItemObject(int id)
{
    ScriptInvItem item;
    item.id = id;
    return item;
}

ScriptDialog DialogObject(int id)
{
    ScriptDialog dialog;
    dialog.id = id;
    return dialog;
}

ScriptGUI GuiObject(int id)
{
    ScriptGUI gui;
    gui.id = id;
    return gui;
}

// Tells if the control is an element of one of the game's control lists ('game' names them as for ControlOf)
template <typename G>
bool IsControlOf(G &game, const GUIControl *control)
{
    auto in = [control](const auto &list)
    {
        return std::any_of(list.begin(), list.end(),
                           [control](const GUIControl &element) { return &element == control; });
    };
    return in(game.GuiButtons) || in(game.GuiLabels) || in(game.GuiInvWindows) || in(game.GuiSliders) ||
           in(game.GuiTextBoxes) || in(game.GuiListBoxes);
}

// The values of the fields of GuiField in GUI g and in its controls of the game's lists ('game' names them as for
// ControlOf), in the order of GuiField
template <typename G>
std::vector<int> GuiFieldValues(G &game, int g)
{
    return {game.Guis[g].GetX(),
            game.GuiButtons[g].GetTextColor(),
            game.GuiLabels[g].GetTextColor(),
            game.GuiInvWindows[g].GetItemWidth(),
            game.GuiListBoxes[g].GetSelectedBgColor(),
            game.GuiSliders[g].GetMaxValue(),
            game.GuiTextBoxes[g].GetTextColor()};
}

// Sets the fields of GuiField in GUI g of the current game and its controls to GuiValue(g, field, base), through the
// script functions, on the elements that the script reaches: the GUI by its index, each control by its address in the
// live list
void SetGuiValues(int g, int base)
{
    Game &game = Game::Current();
    ScriptGUI gui = GuiObject(g);
    GUI_SetX(&gui, GuiValue(g, kGuiX, base));
    Button_SetTextColor(&game.GuiButtons[g], GuiValue(g, kButtonTextColor, base));
    Label_SetTextColor(&game.GuiLabels[g], GuiValue(g, kLabelTextColor, base));
    InvWindow_SetItemWidth(&game.GuiInvWindows[g], GuiValue(g, kInvWindowItemWidth, base));
    ListBox_SetSelectedBackColor(&game.GuiListBoxes[g], GuiValue(g, kListBoxSelectedBgColor, base));
    Slider_SetMax(&game.GuiSliders[g], GuiValue(g, kSliderMax, base));
    TextBox_SetTextColor(&game.GuiTextBoxes[g], GuiValue(g, kTextBoxTextColor, base));
}

// The text a script function returned (nullptr as an empty text)
std::string TextOf(const char *text)
{
    return text ? text : "";
}

// The bytes of a property map as a block of records holds it (a Map<String, String> of a record, field_table.h)
std::vector<uint8_t> PropertyRecordBytes(const StringIMap &map)
{
    std::vector<uint8_t> bytes;
    RecordOutput rec(bytes);
    FieldValue<StringIMap>::Write(map, rec);
    return bytes;
}

// The position in the save of the block of that name: of its header (after its opening tag: its size, flags, data size,
// inflated size: savegame_blocks.cpp) and of its data, and the data's size. False if the save does not have the block.
bool FindBlock(const std::vector<uint8_t> &save, const std::string &name, size_t &header_pos, size_t &data_pos,
               size_t &data_size)
{
    const std::string tag = "<" + name + ">";
    const auto at = std::search(save.begin(), save.end(), tag.begin(), tag.end());
    if (at == save.end())
        return false;
    header_pos = static_cast<size_t>(at - save.begin()) + tag.size();
    Stream in(std::make_unique<VectorStream>(save));
    in.Seek(static_cast<soff_t>(header_pos), kSeekBegin);
    const int32_t header_size = in.ReadInt32();
    in.ReadInt32(); // flags
    const int32_t size = in.ReadInt32();
    data_pos = header_pos + static_cast<size_t>(header_size);
    if (header_size < 0 || size < 0 || data_pos + size > save.size())
        return false;
    data_size = static_cast<size_t>(size);
    return true;
}

// The data of the save's block of that name (FindBlock). Empty if the save does not have the block.
std::vector<uint8_t> BlockData(const std::vector<uint8_t> &save, const std::string &name)
{
    size_t header_pos = 0, data_pos = 0, data_size = 0;
    if (!FindBlock(save, name, header_pos, data_pos, data_size))
        return {};
    return std::vector<uint8_t>(save.begin() + data_pos, save.begin() + data_pos + data_size);
}

// One kind of game entity that has custom properties, as a script reaches it: how many the game has, the script
// functions that get and set a number and a text property of element i, the definition's values of element i, and the
// save block that holds the values set during play (none for the audio clips)
struct PropertyKind
{
    std::string Name;
    int Count = 0;
    std::function<int(int, const char *)> GetNumber;
    std::function<std::string(int, const char *)> GetText;
    std::function<bool(int, const char *, int)> SetNumber;
    std::function<bool(int, const char *, const char *)> SetText;
    std::function<const StringIMap &(const GameDef &, int)> Definition;
    SaveCmpSelection Component = kSaveCmp_None;
    const char *ComponentName = nullptr;
};

void AddGuiPropertyKinds(std::vector<PropertyKind> &kinds);
// The lines in which the GUIs, their controls and the button animations of two games differ, by their records' tables
// (defined with the whole game's comparison, ChangedFields)
void AddGuiLines(std::vector<std::string> &lines, const Game &restored, const Game &started);
// Clears the redraw flags of every GUI and control of the game (Transient: a restore sets them on what it reads)
void ClearGuiRedrawFlags(Game &game);

// The kinds of game entities that have custom properties: characters, inventory items, dialogs, audio clips, GUIs and
// the six types of GUI control
std::vector<PropertyKind> PropertyKinds()
{
    std::vector<PropertyKind> kinds;
    {
        PropertyKind kind;
        kind.Name = "character";
        kind.Count = kCharacterCount;
        kind.GetNumber = [](int i, const char *name)
        { return Character_GetProperty(&Game::Current().Characters[i], name); };
        kind.GetText = [](int i, const char *name)
        { return TextOf(Character_GetTextProperty(&Game::Current().Characters[i], name)); };
        kind.SetNumber = [](int i, const char *name, int value)
        { return Character_SetProperty(&Game::Current().Characters[i], name, value); };
        kind.SetText = [](int i, const char *name, const char *value)
        { return Character_SetTextProperty(&Game::Current().Characters[i], name, value); };
        kind.Definition = [](const GameDef &def, int i) -> const StringIMap & { return def.Characters[i].Properties; };
        kind.Component = kSaveCmp_Characters;
        kind.ComponentName = "Characters";
        kinds.push_back(kind);
    }
    {
        PropertyKind kind;
        kind.Name = "inventory item";
        kind.Count = kItemCount;
        kind.GetNumber = [](int i, const char *name)
        {
            ScriptInvItem item = ItemObject(i);
            return InventoryItem_GetProperty(&item, name);
        };
        kind.GetText = [](int i, const char *name)
        {
            ScriptInvItem item = ItemObject(i);
            return TextOf(InventoryItem_GetTextProperty(&item, name));
        };
        kind.SetNumber = [](int i, const char *name, int value)
        {
            ScriptInvItem item = ItemObject(i);
            return InventoryItem_SetProperty(&item, name, value);
        };
        kind.SetText = [](int i, const char *name, const char *value)
        {
            ScriptInvItem item = ItemObject(i);
            return InventoryItem_SetTextProperty(&item, name, value);
        };
        kind.Definition = [](const GameDef &def, int i) -> const StringIMap &
        { return def.InventoryItems[i].Properties; };
        kind.Component = kSaveCmp_InvItems;
        kind.ComponentName = "Inventory Items";
        kinds.push_back(kind);
    }
    {
        PropertyKind kind;
        kind.Name = "dialog";
        kind.Count = kDialogCount;
        kind.GetNumber = [](int i, const char *name)
        {
            ScriptDialog dialog = DialogObject(i);
            return Dialog_GetProperty(&dialog, name);
        };
        kind.GetText = [](int i, const char *name)
        {
            ScriptDialog dialog = DialogObject(i);
            return TextOf(Dialog_GetTextProperty(&dialog, name));
        };
        kind.SetNumber = [](int i, const char *name, int value)
        {
            ScriptDialog dialog = DialogObject(i);
            return Dialog_SetProperty(&dialog, name, value);
        };
        kind.SetText = [](int i, const char *name, const char *value)
        {
            ScriptDialog dialog = DialogObject(i);
            return Dialog_SetTextProperty(&dialog, name, value);
        };
        kind.Definition = [](const GameDef &def, int i) -> const StringIMap & { return def.Dialogs[i].Properties; };
        kind.Component = kSaveCmp_Dialogs;
        kind.ComponentName = "Dialogs";
        kinds.push_back(kind);
    }
    {
        PropertyKind kind;
        kind.Name = "audio clip";
        kind.Count = kAudioClipCount;
        kind.GetNumber = [](int i, const char *name)
        { return AudioClip_GetProperty(&Game::Current().AudioClips[i], name); };
        kind.GetText = [](int i, const char *name)
        { return TextOf(AudioClip_GetTextProperty(&Game::Current().AudioClips[i], name)); };
        kind.SetNumber = [](int i, const char *name, int value)
        { return AudioClip_SetProperty(&Game::Current().AudioClips[i], name, value); };
        kind.SetText = [](int i, const char *name, const char *value)
        { return AudioClip_SetTextProperty(&Game::Current().AudioClips[i], name, value); };
        kind.Definition = [](const GameDef &def, int i) -> const StringIMap & { return def.AudioClips[i].Properties; };
        kinds.push_back(kind);
    }
    AddGuiPropertyKinds(kinds);
    return kinds;
}

// The GUIs and the six types of GUI control, for PropertyKinds
void AddGuiPropertyKinds(std::vector<PropertyKind> &kinds)
{
    {
        PropertyKind kind;
        kind.Name = "GUI";
        kind.Count = kGuiCount;
        kind.GetNumber = [](int i, const char *name)
        {
            ScriptGUI gui = GuiObject(i);
            return GUI_GetProperty(&gui, name);
        };
        kind.GetText = [](int i, const char *name)
        {
            ScriptGUI gui = GuiObject(i);
            return TextOf(GUI_GetTextProperty(&gui, name));
        };
        kind.SetNumber = [](int i, const char *name, int value)
        {
            ScriptGUI gui = GuiObject(i);
            return GUI_SetProperty(&gui, name, value);
        };
        kind.SetText = [](int i, const char *name, const char *value)
        {
            ScriptGUI gui = GuiObject(i);
            return GUI_SetTextProperty(&gui, name, value);
        };
        kind.Definition = [](const GameDef &def, int i) -> const StringIMap & { return def.Guis[i].GetProperties(); };
        kind.Component = kSaveCmp_GUI;
        kind.ComponentName = "GUI";
        kinds.push_back(kind);
    }
    for (GUIControlType type : kControlTypes)
    {
        PropertyKind kind;
        kind.Name = "GUI control of type " + std::to_string(type);
        kind.Count = kGuiCount;
        kind.GetNumber = [type](int i, const char *name)
        { return GUIControl_GetProperty(ControlOf(Game::Current(), type, i), name); };
        kind.GetText = [type](int i, const char *name)
        { return TextOf(GUIControl_GetTextProperty(ControlOf(Game::Current(), type, i), name)); };
        kind.SetNumber = [type](int i, const char *name, int value)
        { return GUIControl_SetProperty(ControlOf(Game::Current(), type, i), name, value); };
        kind.SetText = [type](int i, const char *name, const char *value)
        { return GUIControl_SetTextProperty(ControlOf(Game::Current(), type, i), name, value); };
        kind.Definition = [type](const GameDef &def, int i) -> const StringIMap &
        { return ControlOf(def, type, i)->GetProperties(); };
        kind.Component = kSaveCmp_GUI;
        kind.ComponentName = "GUI";
        kinds.push_back(kind);
    }
}

// The kinds whose values set during play a save holds: all but the audio clips
std::vector<PropertyKind> SavedPropertyKinds()
{
    std::vector<PropertyKind> kinds = PropertyKinds();
    kinds.erase(std::remove_if(kinds.begin(), kinds.end(),
                               [](const PropertyKind &kind) { return kind.Component == kSaveCmp_None; }),
                kinds.end());
    return kinds;
}

// The components that hold the values of the custom properties set during play
const SaveCmpSelection kPropertyComponents =
    static_cast<SaveCmpSelection>(kSaveCmp_Characters | kSaveCmp_InvItems | kSaveCmp_Dialogs | kSaveCmp_GUI);

// Element i of the kind has the schema's defaults
void ExpectDefaults(const PropertyKind &kind, int i)
{
    SCOPED_TRACE(testing::Message() << kind.Name << " " << i);
    EXPECT_EQ(kNumberDefault, kind.GetNumber(i, kNumberProperty));
    EXPECT_EQ(kTextDefault, kind.GetText(i, kTextProperty));
}

// Element i of the kind has the values that the definition gives element 1, or the defaults
void ExpectDefinitionsValues(const PropertyKind &kind, int i)
{
    if (i != 1)
    {
        ExpectDefaults(kind, i);
        return;
    }
    SCOPED_TRACE(testing::Message() << kind.Name << " " << i);
    EXPECT_EQ(kNumberOfElement1, kind.GetNumber(i, kNumberProperty));
    EXPECT_EQ(kTextOfElement1, kind.GetText(i, kTextProperty));
}

} // namespace

// Fixture: a game made by hand (MakeDefinition), started as far as a test can start one (StartGame), in a Game (with
// its Room) and an EngineServices of its own, made the current ones. The engine globals it touches, all reset in
// TearDown:
// - Game::Current(), Room::Current() (the game's own), EngineServices::Current(): the fixture's own
// - the managed pool (pool): the audio clips and the script strings that the getters return; the engine's game keeps
//   its own meanwhile (Game::SetCurrent)
// - the script error state (cc_get_error)
// The tests that call engine_init_game_settings reset the globals it sets (FinishStart). StartGame sets
// GUI::Options.ClipControls while it links the GUIs, and puts it back. RestoreIntoTheRunningGame starts a second game
// and ends the one that was running, as StartWholeGame and EndGame do; it sets the same GUI globals and puts them back.
class GameEntities : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _wasServices = EngineServices::SetCurrent(&_services);
        _wasGame = Game::SetCurrent(_game.get());
        MakeDefinition(Definition());
        StartGame();
    }

    // The services before the game: the fixture's sprite cache, which a test may have attached to the fixture's game
    // (init_sprite_cache), is not switched to the engine's game (Game::SetCurrent switches the current services' cache)
    void TearDown() override
    {
        pool.Reset();
        cc_clear_error();
        EngineServices::SetCurrent(_wasServices);
        Game::SetCurrent(_wasGame);
    }

    // The game's definition, which the test writes as the game file reader would (the engine reads it through
    // Game::Def(), which is const)
    GameDef &Definition() { return _def; }

    // The definition of the pinned start (StartedGameIsAsPinned): MakeDefinition's, with what the start reads of it
    // besides the game state's values: a character whose view's first loop has frames and one whose view's first loop
    // has none (the starting loop), an idle delay, two items that the player starts with, a global speech animation
    // delay with its flag off, the game's error text, and a palette whose middle entries are the rooms' backgrounds
    static void MakeStartDefinition(GameDef &def)
    {
        MakeDefinition(def);
        def.Characters[0].View = kFramedView;
        def.Characters[2].View = kEmptyView;
        def.Characters[2].IdleDelay = 7;
        def.InventoryItems[0].Flags = IFLG_STARTWITH;
        def.InventoryItems[2].Flags = IFLG_STARTWITH;
        def.Options[OPT_GLOBALTALKANIMSPD] = -3;
        def.GameInfo["dev_error_text"] = "Something went wrong";
        for (int i = 0; i < 256; ++i)
        {
            const bool background = i >= 16 && i < 240;
            def.PaletteUses[i] = background ? PAL_BACKGROUND : PAL_GAMEWIDE;
            def.DefaultPalette[i].r = static_cast<unsigned char>(i < 16 ? 10 : (background ? 40 : 1));
            def.DefaultPalette[i].g = static_cast<unsigned char>(i < 16 ? 20 : (background ? 50 : 2));
            def.DefaultPalette[i].b = static_cast<unsigned char>(i < 16 ? 30 : (background ? 60 : 3));
        }
    }

    // GUI g and its controls, as the script functions give them, have the values that SetGuiValues(g, base) sets
    static void ExpectGuiValues(int g, int base)
    {
        SCOPED_TRACE(testing::Message() << "GUI " << g);
        Game &game = Game::Current();
        ScriptGUI gui = GuiObject(g);
        EXPECT_EQ(GuiValue(g, kGuiX, base), GUI_GetX(&gui));
        EXPECT_EQ(GuiValue(g, kButtonTextColor, base), Button_GetTextColor(&game.GuiButtons[g]));
        EXPECT_EQ(GuiValue(g, kLabelTextColor, base), Label_GetTextColor(&game.GuiLabels[g]));
        EXPECT_EQ(GuiValue(g, kInvWindowItemWidth, base), InvWindow_GetItemWidth(&game.GuiInvWindows[g]));
        EXPECT_EQ(GuiValue(g, kListBoxSelectedBgColor, base), ListBox_GetSelectedBackColor(&game.GuiListBoxes[g]));
        EXPECT_EQ(GuiValue(g, kSliderMax, base), Slider_GetMax(&game.GuiSliders[g]));
        EXPECT_EQ(GuiValue(g, kTextBoxTextColor, base), TextBox_GetTextColor(&game.GuiTextBoxes[g]));
    }

    // Live GUI g and its controls have their definitions' values, and the GUI is linked to the live controls
    static void ExpectGuiTakesTheDefinition(int g)
    {
        Game &game = Game::Current();
        EXPECT_EQ(GuiFieldValues(game.Def(), g), GuiFieldValues(game, g)) << "GUI " << g;
        ExpectGuiLinkedToTheLiveControls(g);
    }

    // Each control of live GUI g is the element of the live list that the GUI's reference names, which has the GUI as
    // its parent; none is an element of the definition's lists
    static void ExpectGuiLinkedToTheLiveControls(int g)
    {
        SCOPED_TRACE(testing::Message() << "GUI " << g);
        Game &game = Game::Current();
        const GameDef &game_def = game.Def();
        const GUIMain &gui = game.Guis[g];
        const auto &refs = gui.GetControlRefs();
        ASSERT_EQ(refs.size(), static_cast<size_t>(gui.GetControlCount()));
        for (int i = 0; i < gui.GetControlCount(); ++i)
        {
            SCOPED_TRACE(testing::Message() << "control " << i);
            const GUIControl *control = gui.GetControl(i);
            EXPECT_EQ(ControlOf(game, refs[i].first, refs[i].second), control);
            EXPECT_FALSE(IsControlOf(game_def, control));
            ASSERT_NE(nullptr, control);
            EXPECT_EQ(g, control->GetParentID());
            EXPECT_EQ(i, control->GetID());
        }
    }

    // Does what InitGameState does for these entities that a test can run without fonts, plugins, scripts and a
    // graphics driver: the live copies of the definitions (StartFromDefinitions, as InitGameState), the live GUIs linked
    // to the live controls (GUI::RebuildGUI; with the controls' graphics clipped to their rectangles, so that no font or
    // sprite is measured), the player, the audio clips' ids and their registration with the managed pool
    void StartGame()
    {
        Game &game = *_game;
        const GameDef &game_def = game.Def();
        StartFromDefinitions(game);
        for (int i = 0; i < game_def.CharacterCount; ++i)
            game.Characters[i].ID = i;
        const bool clip_controls = GUI::Options.ClipControls;
        GUI::Options.ClipControls = true;
        GUIRefCollection gui_control_refs(game.GuiButtons, game.GuiInvWindows, game.GuiLabels, game.GuiListBoxes,
                                          game.GuiSliders, game.GuiTextBoxes);
        HError err = GUI::RebuildGUI(game.Guis, gui_control_refs);
        GUI::Options.ClipControls = clip_controls;
        EXPECT_TRUE(err) << err->FullMessage().GetCStr();
        game.Play.DefaultAudioTypeVolumes.assign(game.AudioClipTypes.size(), -1);
        RegisterAudioObjects(game);
        setup_player_character(game.PlayerCharacterID);
    }

    // Starts a game as a new game starts (TestGame::StartWholeGame), expecting the start to succeed
    static void StartWholeGame(Game &game)
    {
        HError err = TestGame::StartWholeGame(game);
        EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
    }

    // Starts the game again from its definition: the managed pool emptied, the definition made again, the game
    // started. The custom properties' values set during play go with the live copies that the start replaces.
    void RestartGame()
    {
        pool.Reset();
        MakeDefinition(Definition());
        StartGame();
    }

    // Starts the fixture's game as a new game starts (StartWholeGame), for a test that restores into it: the restore
    // exchanges the game's contents with a game started so
    void StartForRestore()
    {
        pool.Reset();
        StartWholeGame(*_game);
    }

    // Reads the components of the save into a new game on the fixture's game's definition as RestoreGameState does
    // (ReadSaveIntoGame: the new game started aside, cleared for the restore, the components that the selection leaves
    // out read from the running game, the save read). The new game's start clips the GUIs' controls and needs the GUI's
    // color depth, as StartWholeGame; both are put back. Reads the global script's data size: the caller gives the game
    // one (EmptyScripts). The save's format is this engine's unless format says another (a save of an earlier revision).
    static HSaveError ReadIntoNewGame(const std::vector<uint8_t> &buf, SaveCmpSelection cmp, RestoredData &r_data,
                                      Game &incoming, const SaveDataFormat &format = SaveDataFormat())
    {
        const bool clip_controls = GUI::Options.ClipControls;
        const int gui_color_depth = GUI::Context.GameColorDepth;
        GUI::Options.ClipControls = true;
        GUI::Context.GameColorDepth = 32;
        PreservedParams pp;
        FillPreservedParams(pp);
        Stream in(std::make_unique<VectorStream>(buf));
        HSaveError err = ReadSaveIntoGame(&in, format, cmp, pp, r_data, Game::Current(), incoming);
        GUI::Context.GameColorDepth = gui_color_depth;
        GUI::Options.ClipControls = clip_controls;
        return err;
    }

    // Restores the components of the save into the running game as RestoreGameState does before it enters the restored
    // game: the save read into a new game (ReadIntoNewGame), what a restore keeps given to it (KeepAcrossRestore), the
    // contents exchanged with the running game (Game::ExchangeContents), the game that was running ended (EndGame). The fixture's game is started as a new game is (StartForRestore) and has an empty global
    // script meanwhile.
    HSaveError RestoreIntoTheRunningGame(const std::vector<uint8_t> &buf, SaveCmpSelection cmp)
    {
        Game &game = *_game;
        EmptyScripts scripts(game);
        RestoredData r_data;
        std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
        HSaveError err = ReadIntoNewGame(buf, cmp, r_data, *incoming);
        if (err)
        {
            KeepAcrossRestore(game, *incoming);
            game.ExchangeContents(*incoming);
        }
        EndGame(*incoming);
        return err;
    }

    // The definition of StartWithSpriteFile: MakeDefinition's, with the game file's flag SPF_KEEPDEPTH for
    // kKeepDepthSprite and kMissingSprite
    static void MakeSpriteDefinition(GameDef &def)
    {
        MakeDefinition(def);
        def.SpriteInfos[kKeepDepthSprite].Flags = SPF_KEEPDEPTH;
        def.SpriteInfos[kMissingSprite].Flags = SPF_KEEPDEPTH;
    }

    // The sprite table of MakeSpriteDefinition, made apart: what the definition's table must stay
    static std::vector<SpriteInfo> LoadedSpriteInfos()
    {
        GameDef made;
        MakeSpriteDefinition(made);
        return made.SpriteInfos;
    }

    // Starts the game again from its definition, with its sprites as the engine has them: the fixture's sprite cache
    // attached to the live sprite table with the engine's callbacks (init_sprite_cache, at engine start), the
    // definition with the game file's flags (MakeSpriteDefinition), the game started (StartGame, then the cache
    // enlarged to the game's sprite count, as InitGameState), then the sprite file opened (as engine_init_sprites)
    void StartWithSpriteFile()
    {
        EngineServices &services = EngineServices::Current();
        init_sprite_cache();
        pool.Reset();
        MakeSpriteDefinition(Definition());
        StartGame();
        services.Sprites.EnlargeTo(static_cast<sprkey_t>(Definition().SpriteInfos.size()) - 1);
        services.Sprites.Reset();
        if (_spriteFile.empty())
            _spriteFile = MakeSpriteFile();
        HError err =
            services.Sprites.InitFile(std::make_unique<Stream>(std::make_unique<VectorStream>(_spriteFile)), nullptr);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    }

    // The started game's sprite table after StartWithSpriteFile: the sprite file's sizes, the game file's flags; the
    // missing sprite is an empty slot, its flag dropped by the cache; the sprites past the file's are the definition's
    static void ExpectSpritesStartedWithTheFile()
    {
        Game &game = Game::Current();
        const GameDef &def = game.Def();
        ASSERT_EQ(def.SpriteInfos.size(), game.SpriteInfos.size());
        for (int i = 0; i < static_cast<int>(game.SpriteInfos.size()); ++i)
        {
            SCOPED_TRACE(testing::Message() << "sprite " << i);
            const SpriteInfo &info = game.SpriteInfos[i];
            if (i < kFileSpriteCount && i != kMissingSprite)
            {
                EXPECT_EQ(kFileSpriteSize, info.Width);
                EXPECT_EQ(kFileSpriteSize, info.Height);
                EXPECT_EQ(32, info.ColorDepth);
                EXPECT_EQ(def.SpriteInfos[i].Flags, info.Flags);
            }
            else if (i == kMissingSprite)
            {
                EXPECT_FALSE(info.IsValid());
                EXPECT_EQ(0u, info.Flags);
            }
            else
            {
                EXPECT_EQ(def.SpriteInfos[i].Width, info.Width);
                EXPECT_EQ(def.SpriteInfos[i].Height, info.Height);
                EXPECT_EQ(def.SpriteInfos[i].Flags, info.Flags);
            }
        }
        EXPECT_EQ(static_cast<uint32_t>(SPF_KEEPDEPTH), game.SpriteInfos[kKeepDepthSprite].Flags);
    }

    // Finishes the start as the engine does after what the fixture's start (StartGame) does of InitGameState: the
    // game's starting values (StartGameValues, with no fonts loaded: font 0 is 0 high), then engine_init_game_settings.
    // Puts back the globals that the latter sets outside the fixture's contexts: the GUI options, the GUI data version,
    // the bitmap library's palette. The GUI's color depth is set for them, as InitGameState sets it before
    // (GUI::GetStandardColor asserts it).
    static void FinishStart()
    {
        Game &game = Game::Current();
        const EngineServices &services = EngineServices::Current();
        const auto gui_options = GUI::Options;
        const GameDataVersion gui_data_version = GUI::DataVersion;
        const int gui_color_depth = GUI::Context.GameColorDepth;
        PALETTE palette;
        get_palette(palette);

        GUI::Context.GameColorDepth = 32;
        StartGameValues(game, services.Config, false);
        engine_init_game_settings();

        set_palette_range(palette, 0, PAL_SIZE - 1, 0);
        GUI::Context.GameColorDepth = gui_color_depth;
        GUI::DataVersion = gui_data_version;
        GUI::Options = gui_options;
    }

    static bool Save(SaveCmpSelection cmp, std::vector<uint8_t> &buf, std::string &error)
    {
        return SaveAgainst(nullptr, cmp, buf, error);
    }

    // Writes the blocks of cmp from the current game, not compressed, leaving out the objects of the entity lists that
    // equal the baseline's (WriteAll); every object with a null baseline
    static bool SaveAgainst(const Game *baseline, SaveCmpSelection cmp, std::vector<uint8_t> &buf, std::string &error)
    {
        buf.clear();
        Stream out(std::make_unique<VectorStream>(buf, kStream_Write));
        HSaveError err = SavegameBlocks::WriteAll(&out, cmp, false, 0u, baseline);
        if (!err)
            error = err->FullMessage().GetCStr();
        return static_cast<bool>(err);
    }

    // Starts the baseline of a save on the current game's definition as SaveGameState starts it (StartSaveBaseline: the
    // start of the game that a restore reads into). The new game's start clips the GUIs' controls and needs the GUI's
    // color depth, as StartWholeGame; both are put back. The caller ends it (EndGame).
    static std::unique_ptr<Game> StartBaseline()
    {
        const bool clip_controls = GUI::Options.ClipControls;
        const int gui_color_depth = GUI::Context.GameColorDepth;
        GUI::Options.ClipControls = true;
        GUI::Context.GameColorDepth = 32;
        std::unique_ptr<Game> baseline = StartSaveBaseline(Game::Current());
        GUI::Context.GameColorDepth = gui_color_depth;
        GUI::Options.ClipControls = clip_controls;
        return baseline;
    }

    static HSaveError Restore(const std::vector<uint8_t> &buf, SaveCmpSelection cmp)
    {
        Stream in(std::make_unique<VectorStream>(buf));
        PreservedParams pp;
        RestoredData r_data;
        return SavegameBlocks::ReadAll(&in, kSaveRev_Current, cmp, pp, r_data);
    }

    // Changes the fields of a role in the parts of an element (AlterFields): its definition's (Def) and, unless State is
    // void, its play state's
    template <typename Def, typename State, typename T>
    static void AlterParts(T &element, FieldRole role)
    {
        AlterFields<Def>(element, role);
        if constexpr (!std::is_void_v<State>)
            AlterFields<State>(element, role);
    }

    // The fields in which two elements differ, a line each (DiffFields), by the tables of their parts as AlterParts
    template <typename Def, typename State, typename T>
    static std::vector<String> DiffParts(const T &a, const T &b)
    {
        std::vector<String> lines = DiffFields<Def>(a, b);
        if constexpr (!std::is_void_v<State>)
        {
            for (const String &line : DiffFields<State>(a, b))
                lines.push_back(line);
        }
        return lines;
    }

    // The round trip of the live elements of one kind (elements(game) lists them, by address), by the rows of their
    // definition's table (Def) and of their play state's (State; void if the element has none): in each element the
    // saved fields are altered (AlterFields: what the game changed during play), which gives the expected element, and
    // then the fields from the definition; keep, if given, restores after each what the engine keeps true between two
    // fields. The component cmp is saved, the game started again from its definition
    // (RestartGame) and the save restored. Returns the fields of the restored elements that differ from the expected
    // ones: a saved field that the save lost, or a field from the definition that the start did not give again. The
    // start gives the definition's values back (StartFromDefinitions, from InitGameState), not the restore, which
    // reads only the saved fields into the live elements; nothing writes the other fields during play, so a restore
    // into a running game finds the definition's values there too.
    template <typename T, typename Def, typename State, typename Elements>
    std::string RoundTripPartsLosses(SaveCmpSelection cmp, Elements elements, void (*keep)(T &) = nullptr)
    {
        Game &game = Game::Current();
        std::vector<T> expected;
        for (T *element : elements(game))
        {
            const T started = *element;
            AlterParts<Def, State>(*element, FieldRole::Saved);
            if (keep)
                keep(*element);
            expected.push_back(*element);
            EXPECT_FALSE((DiffParts<Def, State>(started, *element).empty()))
                << "the element has no saved field to alter";
            AlterParts<Def, State>(*element, FieldRole::FromDefinition);
            if (keep)
                keep(*element);
            EXPECT_FALSE((DiffParts<Def, State>(expected.back(), *element).empty()))
                << "the element has no field from the definition";
        }
        EXPECT_FALSE(expected.empty());
        std::vector<uint8_t> saved;
        std::string error;
        if (!Save(cmp, saved, error))
            return "the save failed: " + error;

        RestartGame();
        HSaveError err = Restore(saved, cmp);
        if (!err)
            return std::string("the restore failed: ") + err->FullMessage().GetCStr();
        const std::vector<T *> restored = elements(game);
        if (restored.size() != expected.size())
            return "the game has another count of elements";
        std::string lost;
        for (size_t i = 0; i < expected.size(); ++i)
        {
            for (const String &line : DiffParts<Def, State>(expected[i], *restored[i]))
                lost += "element " + std::to_string(i) + ": " + line.GetCStr() + "\n";
        }
        return lost;
    }

    // The same for elements whose type is their definition's, with no play state
    template <typename T, typename Elements>
    std::string RoundTripLosses(SaveCmpSelection cmp, Elements elements, void (*keep)(T &) = nullptr)
    {
        return RoundTripPartsLosses<T, T, void>(cmp, elements, keep);
    }

    // Item i, as its getters give it, against its definition
    static void ExpectItemTakesTheDefinition(int i)
    {
        SCOPED_TRACE(testing::Message() << "item " << i);
        const InventoryItemDef &def = Game::Current().Def().InventoryItems[i];
        ScriptInvItem item = ItemObject(i);
        EXPECT_EQ(def.Sprite, InventoryItem_GetGraphic(&item));
        EXPECT_EQ(def.CursorSprite, InventoryItem_GetCursorGraphic(&item));
        EXPECT_EQ(def.CursorHotspotX, InventoryItem_GetCursorHotspotX(&item));
        EXPECT_EQ(def.CursorHotspotY, InventoryItem_GetCursorHotspotY(&item));
        EXPECT_EQ(static_cast<int>(def.CursorHotspotAlignment), InventoryItem_GetCursorHotspotAlignment(&item));
        EXPECT_STREQ(def.Name.GetCStr(), InventoryItem_GetName_New(&item));
    }

    // Cursor i against its definition: the graphic through its getter, the fields without one directly
    static void ExpectCursorTakesTheDefinition(int i)
    {
        SCOPED_TRACE(testing::Message() << "cursor " << i);
        Game &game = Game::Current();
        const MouseCursorDef &def = game.Def().MouseCursors[i];
        EXPECT_EQ(def.Sprite, Mouse_GetModeGraphic(i));
        EXPECT_EQ(def.HotspotX, game.MouseCursors[i].HotspotX);
        EXPECT_EQ(def.HotspotY, game.MouseCursors[i].HotspotY);
        EXPECT_EQ(def.View, game.MouseCursors[i].View);
        EXPECT_EQ(def.AnimationDelay, game.MouseCursors[i].AnimationDelay);
        EXPECT_EQ(def.Flags, game.MouseCursors[i].Flags);
    }

    // Frame of the framed view against its definition, through the getters
    static void ExpectFrameTakesTheDefinition(int loop, int frame)
    {
        SCOPED_TRACE(testing::Message() << "loop " << loop << " frame " << frame);
        const ViewFrameDef &def = Game::Current().Def().Views[kFramedView].Loops[loop].Frames[frame];
        ScriptViewFrame svf(kFramedView, loop, frame);
        EXPECT_EQ(def.Sprite, ViewFrame_GetGraphic(&svf));
        EXPECT_EQ(def.OffsetX, ViewFrame_GetXOffset(&svf));
        EXPECT_EQ(def.OffsetY, ViewFrame_GetYOffset(&svf));
        EXPECT_EQ(def.Delay, ViewFrame_GetSpeed(&svf));
        EXPECT_EQ(static_cast<int>(GfxDef::GetFlipFromFlags(def.Flags)), ViewFrame_GetFlipped(&svf));
        EXPECT_EQ(def.LinkedAudio < 0 ? nullptr : Game_GetAudioClip(def.LinkedAudio), ViewFrame_GetLinkedAudio(&svf));
        EXPECT_STREQ(def.EventName.GetCStr(), ViewFrame_GetEventName(&svf));
    }

    // Option o (0-based) of dialog d against its definition, through the getters, and its flags
    static void ExpectOptionTakesTheDefinition(int d, int o)
    {
        SCOPED_TRACE(testing::Message() << "dialog " << d << " option " << o);
        Game &game = Game::Current();
        const DialogOptionDef &def = game.Def().Dialogs[d].Options[o];
        ScriptDialog dialog = DialogObject(d);
        const int expected_state = (def.Flags & DFLG_OFFPERM) ? 2 : (def.Flags & DFLG_ON) ? 1 : 0;
        EXPECT_EQ(expected_state, Dialog_GetOptionState(&dialog, o + 1));
        EXPECT_EQ((def.Flags & DFLG_HASBEENCHOSEN) ? 1 : 0, Dialog_HasOptionBeenChosen(&dialog, o + 1));
        EXPECT_STREQ(def.Text.GetCStr(), Dialog_GetOptionText(&dialog, o + 1));
        EXPECT_EQ(def.Flags, game.Dialogs[d].Options[o].Flags);
    }

    // Audio type i against its definition, through the getters
    static void ExpectAudioTypeTakesTheDefinition(int i)
    {
        SCOPED_TRACE(testing::Message() << "audio type " << i);
        const AudioClipTypeDef &def = Game::Current().Def().AudioClipTypes[i];
        EXPECT_EQ(def.CrossfadeSpeed, Game_GetAudioTypeCrossfadeSpeed(i));
        EXPECT_EQ(def.VolumeReductionWhileSpeechPlaying, Game_GetAudioTypeSpeechVolumeDrop(i));
    }

    // The game's definition (Game::Def()) is still the one MakeDefinition made: what the game changes, setters and
    // restores, goes to the live copies. Every field that a setter or a restore writes in a live copy is compared.
    static void ExpectDefinitionAsMade()
    {
        GameDef made;
        MakeDefinition(made);
        const GameDef &def = Game::Current().Def();
        ASSERT_EQ(made.InventoryItems.size(), def.InventoryItems.size());
        for (size_t i = 0; i < made.InventoryItems.size(); ++i)
        {
            SCOPED_TRACE(testing::Message() << "item " << i);
            EXPECT_STREQ(made.InventoryItems[i].Name.GetCStr(), def.InventoryItems[i].Name.GetCStr());
            EXPECT_EQ(made.InventoryItems[i].Sprite, def.InventoryItems[i].Sprite);
            EXPECT_EQ(made.InventoryItems[i].CursorSprite, def.InventoryItems[i].CursorSprite);
            EXPECT_EQ(made.InventoryItems[i].CursorHotspotX, def.InventoryItems[i].CursorHotspotX);
            EXPECT_EQ(made.InventoryItems[i].CursorHotspotY, def.InventoryItems[i].CursorHotspotY);
            EXPECT_EQ(made.InventoryItems[i].CursorHotspotAlignment, def.InventoryItems[i].CursorHotspotAlignment);
        }
        ASSERT_EQ(made.MouseCursors.size(), def.MouseCursors.size());
        for (size_t i = 0; i < made.MouseCursors.size(); ++i)
        {
            SCOPED_TRACE(testing::Message() << "cursor " << i);
            EXPECT_EQ(made.MouseCursors[i].Sprite, def.MouseCursors[i].Sprite);
            EXPECT_EQ(made.MouseCursors[i].HotspotX, def.MouseCursors[i].HotspotX);
            EXPECT_EQ(made.MouseCursors[i].HotspotY, def.MouseCursors[i].HotspotY);
            EXPECT_EQ(made.MouseCursors[i].View, def.MouseCursors[i].View);
            EXPECT_EQ(made.MouseCursors[i].AnimationDelay, def.MouseCursors[i].AnimationDelay);
            EXPECT_EQ(made.MouseCursors[i].Flags, def.MouseCursors[i].Flags);
        }
        ASSERT_EQ(made.Views.size(), def.Views.size());
        for (size_t v = 0; v < made.Views.size(); ++v)
        {
            ASSERT_EQ(made.Views[v].LoopCount, def.Views[v].LoopCount);
            for (int loop = 0; loop < made.Views[v].LoopCount; ++loop)
            {
                ASSERT_EQ(made.Views[v].Loops[loop].FrameCount, def.Views[v].Loops[loop].FrameCount);
                for (int frame = 0; frame < made.Views[v].Loops[loop].FrameCount; ++frame)
                {
                    SCOPED_TRACE(testing::Message() << "view " << v << " loop " << loop << " frame " << frame);
                    const ViewFrameDef &made_vf = made.Views[v].Loops[loop].Frames[frame];
                    const ViewFrameDef &vf = def.Views[v].Loops[loop].Frames[frame];
                    EXPECT_EQ(made_vf.Sprite, vf.Sprite);
                    EXPECT_EQ(made_vf.OffsetX, vf.OffsetX);
                    EXPECT_EQ(made_vf.OffsetY, vf.OffsetY);
                    EXPECT_EQ(made_vf.Delay, vf.Delay);
                    EXPECT_EQ(made_vf.Flags, vf.Flags);
                    EXPECT_EQ(made_vf.LinkedAudio, vf.LinkedAudio);
                    EXPECT_STREQ(made_vf.EventName.GetCStr(), vf.EventName.GetCStr());
                }
            }
        }
        ASSERT_EQ(made.Dialogs.size(), def.Dialogs.size());
        for (size_t d = 0; d < made.Dialogs.size(); ++d)
        {
            ASSERT_EQ(made.Dialogs[d].Options.size(), def.Dialogs[d].Options.size());
            for (size_t o = 0; o < made.Dialogs[d].Options.size(); ++o)
            {
                SCOPED_TRACE(testing::Message() << "dialog " << d << " option " << o);
                EXPECT_STREQ(made.Dialogs[d].Options[o].Text.GetCStr(), def.Dialogs[d].Options[o].Text.GetCStr());
                EXPECT_EQ(made.Dialogs[d].Options[o].Flags, def.Dialogs[d].Options[o].Flags);
            }
        }
        ASSERT_EQ(made.AudioClipTypes.size(), def.AudioClipTypes.size());
        for (size_t i = 0; i < made.AudioClipTypes.size(); ++i)
        {
            SCOPED_TRACE(testing::Message() << "audio type " << i);
            EXPECT_EQ(made.AudioClipTypes[i].CrossfadeSpeed, def.AudioClipTypes[i].CrossfadeSpeed);
            EXPECT_EQ(made.AudioClipTypes[i].VolumeReductionWhileSpeechPlaying,
                      def.AudioClipTypes[i].VolumeReductionWhileSpeechPlaying);
        }
        ASSERT_EQ(made.AudioClips.size(), def.AudioClips.size());
        for (size_t i = 0; i < made.AudioClips.size(); ++i)
            EXPECT_EQ(made.AudioClips[i].ID, def.AudioClips[i].ID) << "clip " << i;
        for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
            EXPECT_EQ(made.Options[opt], def.Options[opt]) << "option " << opt;
        EXPECT_EQ(made.PlayerCharacterID, def.PlayerCharacterID);
        EXPECT_EQ(made.DialogBulletSprite, def.DialogBulletSprite);
        EXPECT_EQ(made.InventoryCursorHotspotSprite, def.InventoryCursorHotspotSprite);
        EXPECT_EQ(made.InventoryCursorHotspotColor, def.InventoryCursorHotspotColor);
        EXPECT_EQ(made.InventoryCursorHotspotCrossColor, def.InventoryCursorHotspotCrossColor);
        EXPECT_EQ(made.DefaultLipSyncFrame, def.DefaultLipSyncFrame);
        ExpectSameSpriteInfos(made.SpriteInfos, def.SpriteInfos);
        ASSERT_EQ(made.Guis.size(), def.Guis.size());
        ASSERT_EQ(made.GuiButtons.size(), def.GuiButtons.size());
        ASSERT_EQ(made.GuiLabels.size(), def.GuiLabels.size());
        ASSERT_EQ(made.GuiInvWindows.size(), def.GuiInvWindows.size());
        ASSERT_EQ(made.GuiListBoxes.size(), def.GuiListBoxes.size());
        ASSERT_EQ(made.GuiSliders.size(), def.GuiSliders.size());
        ASSERT_EQ(made.GuiTextBoxes.size(), def.GuiTextBoxes.size());
        for (int g = 0; g < static_cast<int>(made.Guis.size()); ++g)
        {
            SCOPED_TRACE(testing::Message() << "GUI " << g);
            EXPECT_EQ(GuiFieldValues(made, g), GuiFieldValues(def, g));
            EXPECT_EQ(made.Guis[g].GetControlRefs(), def.Guis[g].GetControlRefs());
        }
    }

    // The started game's items, cursors, view frames, dialog options, audio types, audio clips, options and values,
    // through the getters where there are some, against its definition
    static void ExpectStartedFromTheDefinitions()
    {
        Game &game = Game::Current();
        const GameDef &def = game.Def();
        for (int i = 0; i < kItemCount; ++i)
            ExpectItemTakesTheDefinition(i);
        for (int i = 0; i < kCursorCount; ++i)
            ExpectCursorTakesTheDefinition(i);
        for (int loop = 0; loop < kLoopCount; ++loop)
        {
            for (int frame = 0; frame < kFrameCount; ++frame)
                ExpectFrameTakesTheDefinition(loop, frame);
        }
        EXPECT_EQ(def.Views[kEmptyView].LoopCount, game.Views[kEmptyView].LoopCount);
        EXPECT_EQ(def.Views[kEmptyView].Loops[0].FrameCount, game.Views[kEmptyView].Loops[0].FrameCount);
        for (int d = 0; d < kDialogCount; ++d)
        {
            for (int o = 0; o < kOptionCount; ++o)
                ExpectOptionTakesTheDefinition(d, o);
        }
        for (int i = 0; i < kAudioTypeCount; ++i)
            ExpectAudioTypeTakesTheDefinition(i);
        for (int i = 0; i < kAudioClipCount; ++i)
        {
            SCOPED_TRACE(testing::Message() << "clip " << i);
            EXPECT_STREQ(def.AudioClips[i].FileName.GetCStr(), Game_GetAudioClip(i)->FileName.GetCStr());
            EXPECT_EQ(def.AudioClips[i].Type, Game_GetAudioClip(i)->Type);
        }
        for (int opt = OPT_DEBUGMODE; opt <= OPT_HIGHESTOPTION; ++opt)
            EXPECT_EQ(def.Options[opt], GetGameOption(opt)) << "option " << opt;
        EXPECT_EQ(def.Options[OPT_LIPSYNCTEXT], GetGameOption(OPT_LIPSYNCTEXT));
        EXPECT_EQ(def.DialogBulletSprite, DialogOptions_GetBulletGraphic());
        EXPECT_EQ(def.InventoryCursorHotspotSprite, Game_GetInventoryCursorHotspotGraphic());
        EXPECT_EQ(def.InventoryCursorHotspotColor, Game_GetInventoryCursorHotspotColor());
        EXPECT_EQ(def.InventoryCursorHotspotCrossColor, Game_GetInventoryCursorHotspotCrossColor());
        EXPECT_EQ(def.PlayerCharacterID, game.PlayerCharacterID);
        EXPECT_EQ(&game.Characters[def.PlayerCharacterID], game.PlayerChar);
        EXPECT_EQ(def.DefaultLipSyncFrame, game.DefaultLipSyncFrame);
        ExpectSameSpriteInfos(def.SpriteInfos, game.SpriteInfos);
        ASSERT_EQ(def.Guis.size(), game.Guis.size());
        EXPECT_EQ(def.GuiButtons.size(), game.GuiButtons.size());
        EXPECT_EQ(def.GuiLabels.size(), game.GuiLabels.size());
        EXPECT_EQ(def.GuiInvWindows.size(), game.GuiInvWindows.size());
        EXPECT_EQ(def.GuiListBoxes.size(), game.GuiListBoxes.size());
        EXPECT_EQ(def.GuiSliders.size(), game.GuiSliders.size());
        EXPECT_EQ(def.GuiTextBoxes.size(), game.GuiTextBoxes.size());
        for (int g = 0; g < static_cast<int>(game.Guis.size()); ++g)
            ExpectGuiTakesTheDefinition(g);
    }

    EngineServices _services;
    // The game's definition, which the test writes as the loader does, and the game played from it
    GameDef _def;
    std::unique_ptr<Game> _game = std::make_unique<Game>(_def);
    // The sprite file of StartWithSpriteFile, made at its first call
    std::vector<uint8_t> _spriteFile;
    EngineServices *_wasServices = nullptr;
    Game *_wasGame = nullptr;
};

// The four setters of an item write its graphic, its cursor graphic, its name and its cursor hotspot; each of the three
// hotspot setters keeps the other two values. The other items keep their values.
TEST_F(GameEntities, InventoryItemSettersWriteTheItem)
{
    ScriptInvItem item1 = ItemObject(1);
    InventoryItem_SetGraphic(&item1, 61);
    InventoryItem_SetCursorGraphic(&item1, 62);
    InventoryItem_SetName(&item1, "Renamed item");
    EXPECT_EQ(61, InventoryItem_GetGraphic(&item1));
    EXPECT_EQ(62, InventoryItem_GetCursorGraphic(&item1));
    EXPECT_STREQ("Renamed item", InventoryItem_GetName_New(&item1));

    InventoryItem_SetCursorHotspotX(&item1, 13);
    EXPECT_EQ(13, InventoryItem_GetCursorHotspotX(&item1));
    EXPECT_EQ(6, InventoryItem_GetCursorHotspotY(&item1));
    EXPECT_EQ(static_cast<int>(kAlignBottomRight), InventoryItem_GetCursorHotspotAlignment(&item1));
    InventoryItem_SetCursorHotspotY(&item1, 14);
    EXPECT_EQ(13, InventoryItem_GetCursorHotspotX(&item1));
    EXPECT_EQ(14, InventoryItem_GetCursorHotspotY(&item1));
    EXPECT_EQ(static_cast<int>(kAlignBottomRight), InventoryItem_GetCursorHotspotAlignment(&item1));
    InventoryItem_SetCursorHotspotAlignment(&item1, kAlignMiddleCenter);
    EXPECT_EQ(13, InventoryItem_GetCursorHotspotX(&item1));
    EXPECT_EQ(14, InventoryItem_GetCursorHotspotY(&item1));
    EXPECT_EQ(static_cast<int>(kAlignMiddleCenter), InventoryItem_GetCursorHotspotAlignment(&item1));

    ExpectItemTakesTheDefinition(0);
    ExpectItemTakesTheDefinition(2);
    ExpectDefinitionAsMade();
}

// The Mouse functions write a cursor mode's graphic (of the current mode too), hotspot, view and animation delay, and
// its flag of a disabled mode; a view of 0 is none, a delay of SCR_NO_VALUE keeps the delay. The other cursors keep
// their values.
TEST_F(GameEntities, MouseCursorSettersWriteTheCursor)
{
    Game &game = Game::Current();
    Mouse_ChangeCursorGraphic(kLookCursor, 71);
    EXPECT_EQ(71, Mouse_GetModeGraphic(kLookCursor));
    ASSERT_EQ(kPointerCursor, game.Cursor.Mode);
    Mouse_ChangeCursorGraphic(kPointerCursor, 72);
    EXPECT_EQ(72, Mouse_GetModeGraphic(kPointerCursor));

    Mouse_ChangeCursorHotspot(kLookCursor, 8, 9);
    EXPECT_EQ(8, game.MouseCursors[kLookCursor].HotspotX);
    EXPECT_EQ(9, game.MouseCursors[kLookCursor].HotspotY);

    Mouse_ChangeModeView(kLookCursor, 0, 11);
    EXPECT_EQ(-1, game.MouseCursors[kLookCursor].View);
    EXPECT_EQ(11, game.MouseCursors[kLookCursor].AnimationDelay);
    Mouse_ChangeModeView(kLookCursor, kEmptyView + 1, SCR_NO_VALUE);
    EXPECT_EQ(kEmptyView, game.MouseCursors[kLookCursor].View);
    EXPECT_EQ(11, game.MouseCursors[kLookCursor].AnimationDelay);

    Mouse_DisableCursorMode(kLookCursor);
    EXPECT_EQ(0, Mouse_IsModeEnabled(kLookCursor));
    EXPECT_EQ(MCF_STANDARD | MCF_EVENT | MCF_DISABLED, game.MouseCursors[kLookCursor].Flags);
    Mouse_EnableCursorMode(kLookCursor);
    EXPECT_EQ(1, Mouse_IsModeEnabled(kLookCursor));
    EXPECT_EQ(MCF_STANDARD | MCF_EVENT, game.MouseCursors[kLookCursor].Flags);

    ExpectCursorTakesTheDefinition(kUseInvCursor);
    ExpectCursorTakesTheDefinition(kBadViewCursor);
    ExpectDefinitionAsMade();
}

// The "use inventory" cursor shows the player's active item: when the item's cursor graphic or hotspot changes, the
// cursor takes the graphic and the hotspot aligned in the graphic as the item says (update_inv_cursor)
TEST_F(GameEntities, UseInvCursorTakesTheActiveItemsGraphicAndHotspot)
{
    Game &game = Game::Current();
    // no hotspot marker, which would be drawn on the cursor's image
    Game_SetInventoryCursorHotspotColor(0);
    Game_SetInventoryCursorHotspotGraphic(0);
    Mouse_SetCursor(kUseInvCursor);
    game.PlayerChar->ActiveInventory = 1;

    ScriptInvItem item1 = ItemObject(1);
    InventoryItem_SetCursorGraphic(&item1, kCursorSprite);
    EXPECT_EQ(kCursorSprite, Mouse_GetModeGraphic(kUseInvCursor));
    // item 1's hotspot (4, 6), aligned to the bottom right of the sprite
    EXPECT_EQ(4 + kCursorSpriteWidth, game.MouseCursors[kUseInvCursor].HotspotX);
    EXPECT_EQ(6 + kCursorSpriteHeight, game.MouseCursors[kUseInvCursor].HotspotY);

    InventoryItem_SetCursorHotspotX(&item1, 2);
    EXPECT_EQ(2 + kCursorSpriteWidth, game.MouseCursors[kUseInvCursor].HotspotX);
    EXPECT_EQ(6 + kCursorSpriteHeight, game.MouseCursors[kUseInvCursor].HotspotY);
    ExpectCursorTakesTheDefinition(kLookCursor);
    ExpectDefinitionAsMade();
}

// The seven setters of a view frame write the frame; the getters give back what was set. The other frames keep their
// values.
TEST_F(GameEntities, ViewFrameSettersWriteTheFrame)
{
    ScriptViewFrame svf(kFramedView, 1, 1);
    ViewFrame_SetGraphic(&svf, 91);
    EXPECT_EQ(91, ViewFrame_GetGraphic(&svf));
    ViewFrame_SetSpeed(&svf, 4);
    EXPECT_EQ(4, ViewFrame_GetSpeed(&svf));
    ViewFrame_SetXOffset(&svf, -6);
    EXPECT_EQ(-6, ViewFrame_GetXOffset(&svf));
    ViewFrame_SetYOffset(&svf, 8);
    EXPECT_EQ(8, ViewFrame_GetYOffset(&svf));
    EXPECT_EQ(-6, ViewFrame_GetXOffset(&svf));
    ViewFrame_SetFlipped(&svf, kFlip_Both);
    EXPECT_EQ(static_cast<int>(kFlip_Both), ViewFrame_GetFlipped(&svf));
    ViewFrame_SetLinkedAudio(&svf, Game_GetAudioClip(2));
    EXPECT_EQ(Game_GetAudioClip(2), ViewFrame_GetLinkedAudio(&svf));
    ViewFrame_SetEventName(&svf, "thud");
    EXPECT_STREQ("thud", ViewFrame_GetEventName(&svf));
    ViewFrame_SetLinkedAudio(&svf, nullptr);
    EXPECT_EQ(nullptr, ViewFrame_GetLinkedAudio(&svf));

    ExpectFrameTakesTheDefinition(0, 0);
    ExpectFrameTakesTheDefinition(0, 1);
    ExpectFrameTakesTheDefinition(1, 0);
    ExpectDefinitionAsMade();
}

// ViewFrame.YOffset gives the frame's y offset (it gave the x offset, as upstream's ags4 still does)
TEST_F(GameEntities, ViewFrameYOffsetIsTheYOffset)
{
    ScriptViewFrame svf(kFramedView, 0, 1);
    ViewFrame_SetXOffset(&svf, 3);
    ViewFrame_SetYOffset(&svf, 7);
    EXPECT_EQ(3, ViewFrame_GetXOffset(&svf));
    EXPECT_EQ(7, ViewFrame_GetYOffset(&svf));
    ExpectDefinitionAsMade();
}

// Dialog.SetOptionState (the path of SetDialogOption) turns an option off, on, and off for good, after which it stays
// off; Dialog.SetHasOptionBeenChosen sets and clears the "chosen" flag. The other dialog keeps its options.
TEST_F(GameEntities, DialogOptionStatesFollowTheScript)
{
    ScriptDialog dialog0 = DialogObject(0);
    Dialog_SetOptionState(&dialog0, 1, 0);
    EXPECT_EQ(0, Dialog_GetOptionState(&dialog0, 1));
    Dialog_SetOptionState(&dialog0, 1, 1);
    EXPECT_EQ(1, Dialog_GetOptionState(&dialog0, 1));
    Dialog_SetOptionState(&dialog0, 2, 2);
    EXPECT_EQ(2, Dialog_GetOptionState(&dialog0, 2));
    Dialog_SetOptionState(&dialog0, 2, 1);
    EXPECT_EQ(2, Dialog_GetOptionState(&dialog0, 2));

    Dialog_SetHasOptionBeenChosen(&dialog0, 3, true);
    EXPECT_EQ(1, Dialog_HasOptionBeenChosen(&dialog0, 3));
    EXPECT_EQ(1, Dialog_GetOptionState(&dialog0, 3));
    Dialog_SetHasOptionBeenChosen(&dialog0, 3, false);
    EXPECT_EQ(0, Dialog_HasOptionBeenChosen(&dialog0, 3));
    EXPECT_EQ(DFLG_ON | DFLG_NOREPEAT, Game::Current().Dialogs[0].Options[2].Flags);

    for (int o = 0; o < kOptionCount; ++o)
        ExpectOptionTakesTheDefinition(1, o);
    ExpectDefinitionAsMade();
}

// An option that is run (the player chose it) is marked chosen, and keeps its state (run_dialog_option)
TEST_F(GameEntities, RunOptionIsMarkedChosen)
{
    Game &game = Game::Current();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady()) << cc_get_error().ErrorString.GetCStr();
    ScriptDialog dialog0 = DialogObject(0);
    ASSERT_EQ(0, Dialog_HasOptionBeenChosen(&dialog0, 3));

    EXPECT_EQ(0, run_dialog_option(0, 2, kSayChosenNever, false));
    EXPECT_EQ(1, Dialog_HasOptionBeenChosen(&dialog0, 3));
    EXPECT_EQ(DFLG_ON | DFLG_NOREPEAT | DFLG_HASBEENCHOSEN, game.Dialogs[0].Options[2].Flags);
    ExpectOptionTakesTheDefinition(0, 0);
    ExpectOptionTakesTheDefinition(0, 1);
    ExpectDefinitionAsMade();
}

// Dialog.SetOptionText changes the text, and marks the option as having a text of its own (which a save keeps) while
// the text differs from the definition's; set back to the definition's text, the option loses the mark
TEST_F(GameEntities, DialogOptionTextIsSetAndMarked)
{
    Game &game = Game::Current();
    ScriptDialog dialog1 = DialogObject(1);
    Dialog_SetOptionText(&dialog1, 2, "Ask about the weather");
    EXPECT_STREQ("Ask about the weather", Dialog_GetOptionText(&dialog1, 2));
    EXPECT_EQ(DFLG_TEXTSET, game.Dialogs[1].Options[1].Flags);

    Dialog_SetOptionText(&dialog1, 2, "Dialog 1 option 1");
    EXPECT_STREQ("Dialog 1 option 1", Dialog_GetOptionText(&dialog1, 2));
    EXPECT_EQ(0, game.Dialogs[1].Options[1].Flags);
    ExpectOptionTakesTheDefinition(1, 0);
    ExpectOptionTakesTheDefinition(1, 2);
    ExpectDefinitionAsMade();
}

// Game.SetAudioTypeCrossfadeSpeed (clamped to 0..100) and Game.SetAudioTypeSpeechVolumeDrop write the audio type
TEST_F(GameEntities, AudioTypeSettersWriteTheType)
{
    Game_SetAudioTypeCrossfadeSpeed(1, 7);
    EXPECT_EQ(7, Game_GetAudioTypeCrossfadeSpeed(1));
    Game_SetAudioTypeCrossfadeSpeed(1, 150);
    EXPECT_EQ(100, Game_GetAudioTypeCrossfadeSpeed(1));
    Game_SetAudioTypeSpeechVolumeDrop(1, 33);
    EXPECT_EQ(33, Game_GetAudioTypeSpeechVolumeDrop(1));
    EXPECT_EQ(100, Game_GetAudioTypeCrossfadeSpeed(1));

    ExpectAudioTypeTakesTheDefinition(0);
    ExpectAudioTypeTakesTheDefinition(2);
    ExpectDefinitionAsMade();
}

// Game.SetAudioTypeVolume sets the default volume of the type's future clips with VOL_SETFUTUREDEFAULT; a change type
// that is none of the three changes nothing, where the call's log line read its name before or past the array of the
// three names, and formatted the pointer it found there (an access violation in the MSVC build)
TEST_F(GameEntities, AudioTypeVolumeWithAnUnknownChangeTypeChangesNothing)
{
    Game &game = Game::Current();
    Game_SetAudioTypeVolume(1, 40, VOL_SETFUTUREDEFAULT);
    ASSERT_EQ(40, Game_GetAudioTypeVolume(1));
    for (const int change_type : {0, VOL_CHANGEEXISTING - 1, VOL_BOTH + 1, -VOL_BOTH})
    {
        SCOPED_TRACE(change_type);
        Game_SetAudioTypeVolume(1, 70, change_type);
        EXPECT_EQ(40, Game_GetAudioTypeVolume(1));
    }
    EXPECT_EQ(-1, game.Play.DefaultAudioTypeVolumes[0]);
    EXPECT_EQ(-1, game.Play.DefaultAudioTypeVolumes[2]);
}

// SetGameOption changes an option that a script may change and returns the old value; a restricted option keeps its
// value, and the call returns it
TEST_F(GameEntities, GameOptionsSetByTheScript)
{
    Game &game = Game::Current();
    EXPECT_EQ(1, SetGameOption(OPT_PORTRAITSIDE, PORTRAIT_ALTERNATE));
    EXPECT_EQ(PORTRAIT_ALTERNATE, GetGameOption(OPT_PORTRAITSIDE));
    EXPECT_EQ(1, game.Play.SwapPortraitSide);

    EXPECT_EQ(1, SetGameOption(OPT_DEBUGMODE, 0));
    EXPECT_EQ(1, GetGameOption(OPT_DEBUGMODE));
    EXPECT_EQ(1, GetGameOption(OPT_DIALOGNUMBERED));
    ExpectDefinitionAsMade();
}

// The dialog bullet, the inventory cursor's hotspot sprite, color and cross color, and the player character, as the
// script sets them
TEST_F(GameEntities, GameValuesSetByTheScript)
{
    Game &game = Game::Current();
    DialogOptions_SetBulletGraphic(55);
    EXPECT_EQ(55, DialogOptions_GetBulletGraphic());
    Game_SetInventoryCursorHotspotGraphic(56);
    EXPECT_EQ(56, Game_GetInventoryCursorHotspotGraphic());
    Game_SetInventoryCursorHotspotColor(0x00AABBCC);
    EXPECT_EQ(0x00AABBCC, Game_GetInventoryCursorHotspotColor());
    Game_SetInventoryCursorHotspotCrossColor(0x00DDEEFF);
    EXPECT_EQ(0x00DDEEFF, Game_GetInventoryCursorHotspotCrossColor());

    ASSERT_LT(game.DisplayedRoom, 0); // no room is loaded: the new player stays where it is
    Character_SetAsPlayer(&game.Characters[2]);
    EXPECT_EQ(2, game.PlayerCharacterID);
    EXPECT_EQ(&game.Characters[2], game.PlayerChar);
    ExpectDefinitionAsMade();
}

// Each audio clip is its own script object: the managed pool holds the address of its element, which
// Game.AudioClips[i] returns, and a clip's script handle written to a save and read back is that address again. A
// clip's id is its index.
TEST_F(GameEntities, AudioClipsAreScriptObjectsAtTheirElements)
{
    Game &game = Game::Current();
    std::vector<int32_t> handles(kAudioClipCount);
    for (int i = 0; i < kAudioClipCount; ++i)
    {
        SCOPED_TRACE(testing::Message() << "clip " << i);
        AudioClip *clip = &game.AudioClips[i];
        EXPECT_EQ(i, clip->ID);
        EXPECT_EQ(clip, Game_GetAudioClip(i));
        handles[i] = ccGetObjectHandleFromAddress(clip);
        EXPECT_GT(handles[i], 0);
        EXPECT_EQ(clip, ccGetObjectAddressFromHandle(handles[i]));
    }
    EXPECT_EQ(nullptr, Game_GetAudioClip(-1));
    EXPECT_EQ(nullptr, Game_GetAudioClip(kAudioClipCount));

    IScriptObject &manager = ccDynamicAudioClip;
    std::vector<uint8_t> saved(16);
    const int size = manager.Serialize(&game.AudioClips[2], saved.data(), static_cast<int>(saved.size()));
    ASSERT_EQ(4, size);
    saved.resize(static_cast<size_t>(size));
    pool.Reset();
    ASSERT_EQ(nullptr, pool.HandleToAddress(handles[2]));
    Stream in(std::make_unique<VectorStream>(saved));
    ccDynamicAudioClip.Unserialize(handles[2], &in, saved.size());
    EXPECT_EQ(&game.AudioClips[2], ccGetObjectAddressFromHandle(handles[2]));
}

// A restore registers the script objects of a region, a walkable area, a walk-behind and an audio clip at the handles
// that the save gives, which need not be the ones given when the game started; the game's lists of handles
// (Game::Handles, which the script reads by the elements' addresses) take the save's handles
TEST_F(GameEntities, RestoredHandlesOfRoomEntitiesAndClipsAreTheSaves)
{
    Game &game = Game::Current();
    RegisterRoomEntities(game);
    struct Entity
    {
        const char *Name;
        AGSCCDynamicObject *Manager;
        void *Address;
        std::vector<int> *Handles;
        size_t Index;
    };
    const Entity entities[] = {
        {"region", &ccDynamicRegion, &game.ScRegions[3], &game.Handles.Regions, 3},
        {"walkable area", &ccDynamicWalkarea, &game.ScWalkableAreas[4], &game.Handles.WalkableAreas, 4},
        {"walk-behind", &ccDynamicWalkbehind, &game.ScWalkBehinds[5], &game.Handles.WalkBehinds, 5},
        {"audio clip", &ccDynamicAudioClip, &game.AudioClips[2], &game.Handles.AudioClips, 2},
    };
    std::vector<std::vector<uint8_t>> saved;
    for (const Entity &entity : entities)
    {
        SCOPED_TRACE(entity.Name);
        const int handle = (*entity.Handles)[entity.Index];
        ASSERT_GT(handle, 0);
        ASSERT_EQ(entity.Address, ccGetObjectAddressFromHandle(handle));
        std::vector<uint8_t> bytes(16);
        const int size = entity.Manager->Serialize(entity.Address, bytes.data(), static_cast<int>(bytes.size()));
        ASSERT_EQ(4, size);
        bytes.resize(static_cast<size_t>(size));
        saved.push_back(bytes);
    }

    pool.Reset();
    // the handles of the save, which the pool did not give at the start (it gives them from 1 up)
    const int first_saved_handle = 1000;
    for (size_t i = 0; i < std::size(entities); ++i)
    {
        const Entity &entity = entities[i];
        SCOPED_TRACE(entity.Name);
        const int saved_handle = first_saved_handle + static_cast<int>(i);
        ASSERT_NE(saved_handle, (*entity.Handles)[entity.Index]);
        Stream in(std::make_unique<VectorStream>(saved[i]));
        entity.Manager->Unserialize(saved_handle, &in, saved[i].size());
        EXPECT_EQ(entity.Address, ccGetObjectAddressFromHandle(saved_handle));
        EXPECT_EQ(saved_handle, (*entity.Handles)[entity.Index]);
    }
}

// Every saved field of every frame of a view comes back from a save into a game started again: the frames set through
// the seven setters, saved, the game started again from its definition, restored
TEST_F(GameEntities, ViewFramesComeBackFromASave)
{
    for (int loop = 0; loop < kLoopCount; ++loop)
    {
        for (int frame = 0; frame < kFrameCount; ++frame)
        {
            const int n = loop * kFrameCount + frame;
            ScriptViewFrame svf(kFramedView, loop, frame);
            ViewFrame_SetGraphic(&svf, 200 + n);
            ViewFrame_SetXOffset(&svf, -30 - n);
            ViewFrame_SetYOffset(&svf, 40 + n);
            ViewFrame_SetSpeed(&svf, 50 + n);
            ViewFrame_SetFlipped(&svf, (n % 2) == 0 ? kFlip_Vertical : kFlip_Both);
            ViewFrame_SetLinkedAudio(&svf, Game_GetAudioClip((n + 1) % kAudioClipCount));
            ViewFrame_SetEventName(&svf, String::FromFormat("saved%d", n).GetCStr());
        }
    }
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Views, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_Views);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (int loop = 0; loop < kLoopCount; ++loop)
    {
        for (int frame = 0; frame < kFrameCount; ++frame)
        {
            SCOPED_TRACE(testing::Message() << "loop " << loop << " frame " << frame);
            const int n = loop * kFrameCount + frame;
            ScriptViewFrame svf(kFramedView, loop, frame);
            EXPECT_EQ(200 + n, ViewFrame_GetGraphic(&svf));
            EXPECT_EQ(-30 - n, ViewFrame_GetXOffset(&svf));
            EXPECT_EQ(40 + n, ViewFrame_GetYOffset(&svf));
            EXPECT_EQ(50 + n, ViewFrame_GetSpeed(&svf));
            EXPECT_EQ(static_cast<int>((n % 2) == 0 ? kFlip_Vertical : kFlip_Both), ViewFrame_GetFlipped(&svf));
            EXPECT_EQ(Game_GetAudioClip((n + 1) % kAudioClipCount), ViewFrame_GetLinkedAudio(&svf));
            EXPECT_STREQ(String::FromFormat("saved%d", n).GetCStr(), ViewFrame_GetEventName(&svf));
        }
    }
    ExpectDefinitionAsMade();
}

// The six saved fields of an inventory item come back from a save into a game started again, the cursor hotspot's
// alignment included (SavegameContent.CharactersAndItemsAreRestored leaves it out)
TEST_F(GameEntities, InventoryItemsComeBackFromASave)
{
    const FrameAlignment aligns[kItemCount] = {kAlignTopRight, kAlignBottomLeft, kAlignBottomCenter};
    for (int i = 0; i < kItemCount; ++i)
    {
        ScriptInvItem item = ItemObject(i);
        InventoryItem_SetGraphic(&item, 300 + i);
        InventoryItem_SetCursorGraphic(&item, 310 + i);
        InventoryItem_SetCursorHotspotX(&item, 320 + i);
        InventoryItem_SetCursorHotspotY(&item, 330 + i);
        InventoryItem_SetCursorHotspotAlignment(&item, aligns[i]);
        InventoryItem_SetName(&item, String::FromFormat("Saved item %d", i).GetCStr());
    }
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_InvItems, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_InvItems);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (int i = 0; i < kItemCount; ++i)
    {
        SCOPED_TRACE(testing::Message() << "item " << i);
        ScriptInvItem item = ItemObject(i);
        EXPECT_EQ(300 + i, InventoryItem_GetGraphic(&item));
        EXPECT_EQ(310 + i, InventoryItem_GetCursorGraphic(&item));
        EXPECT_EQ(320 + i, InventoryItem_GetCursorHotspotX(&item));
        EXPECT_EQ(330 + i, InventoryItem_GetCursorHotspotY(&item));
        EXPECT_EQ(static_cast<int>(aligns[i]), InventoryItem_GetCursorHotspotAlignment(&item));
        EXPECT_STREQ(String::FromFormat("Saved item %d", i).GetCStr(), InventoryItem_GetName_New(&item));
    }
    ExpectDefinitionAsMade();
}

// The saved fields of the mouse cursors come back from a save into the live cursors of a game started again
TEST_F(GameEntities, MouseCursorsComeBackFromASave)
{
    Game &game = Game::Current();
    Mouse_ChangeCursorGraphic(kLookCursor, 81);
    Mouse_ChangeCursorHotspot(kLookCursor, 6, 7);
    Mouse_ChangeModeView(kLookCursor, 0, 12);
    Mouse_DisableCursorMode(kBadViewCursor);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Cursors, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_Cursors);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(81, Mouse_GetModeGraphic(kLookCursor));
    EXPECT_EQ(6, game.MouseCursors[kLookCursor].HotspotX);
    EXPECT_EQ(7, game.MouseCursors[kLookCursor].HotspotY);
    EXPECT_EQ(-1, game.MouseCursors[kLookCursor].View);
    EXPECT_EQ(12, game.MouseCursors[kLookCursor].AnimationDelay);
    EXPECT_EQ(0, Mouse_IsModeEnabled(kBadViewCursor));
    ExpectCursorTakesTheDefinition(kPointerCursor);
    ExpectCursorTakesTheDefinition(kUseInvCursor);
    ExpectDefinitionAsMade();
}

// The dialog options' states, "chosen" flags and texts come back from a save into the live dialogs of a game started
// again
TEST_F(GameEntities, DialogOptionsComeBackFromASave)
{
    ScriptDialog dialog0 = DialogObject(0);
    ScriptDialog dialog1 = DialogObject(1);
    Dialog_SetOptionState(&dialog0, 1, 0);
    Dialog_SetOptionState(&dialog0, 2, 2);
    Dialog_SetHasOptionBeenChosen(&dialog0, 3, true);
    Dialog_SetOptionText(&dialog1, 2, "Ask about the harbour");
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Dialogs, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_Dialogs);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(0, Dialog_GetOptionState(&dialog0, 1));
    EXPECT_EQ(2, Dialog_GetOptionState(&dialog0, 2));
    EXPECT_EQ(1, Dialog_HasOptionBeenChosen(&dialog0, 3));
    EXPECT_STREQ("Ask about the harbour", Dialog_GetOptionText(&dialog1, 2));
    ExpectOptionTakesTheDefinition(1, 0);
    ExpectOptionTakesTheDefinition(1, 2);
    ExpectDefinitionAsMade();
}

// The audio types' crossfade speeds and speech volume drops come back from a save into the live types of a game started
// again
TEST_F(GameEntities, AudioTypesComeBackFromASave)
{
    Game_SetAudioTypeCrossfadeSpeed(1, 44);
    Game_SetAudioTypeSpeechVolumeDrop(2, 55);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Audio, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_Audio);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(44, Game_GetAudioTypeCrossfadeSpeed(1));
    EXPECT_EQ(55, Game_GetAudioTypeSpeechVolumeDrop(2));
    ExpectAudioTypeTakesTheDefinition(0);
    ExpectDefinitionAsMade();
}

// Every saved field of every inventory item comes back from a save into a game started again, and every field from the
// definition is the definition's again (RoundTripPartsLosses); the rows of InventoryItemDef and InventoryItemState (the
// custom property values set during play) say which field is which, so a field added to either struct is checked here
// without a line of this test changing
TEST_F(GameEntities, EveryInventoryItemFieldIsRestored)
{
    EXPECT_EQ("", (RoundTripPartsLosses<InventoryItem, InventoryItemDef, InventoryItemState>(
                      kSaveCmp_InvItems,
                      [](Game &running)
                      {
                          std::vector<InventoryItem *> items;
                          for (InventoryItem &item : running.InventoryItems)
                              items.push_back(&item);
                          return items;
                      })));
    ExpectDefinitionAsMade();
}

// The same for every mouse cursor (MouseCursorDef's rows)
TEST_F(GameEntities, EveryMouseCursorFieldIsRestored)
{
    EXPECT_EQ("", RoundTripLosses<MouseCursor>(kSaveCmp_Cursors,
                                               [](Game &running)
                                               {
                                                   std::vector<MouseCursor *> cursors;
                                                   for (MouseCursor &cursor : running.MouseCursors)
                                                       cursors.push_back(&cursor);
                                                   return cursors;
                                               }));
    ExpectDefinitionAsMade();
}

// The same for the framed view, by ViewDef's rows: the saved fields are its frames' (ViewFrameDef's rows); the counts,
// the loops' flags and the rest are the definition's (the save holds the counts only to compare them with the game's).
// The counts stay the lists' lengths, which AlterFields does not change and which the save's writer follows.
TEST_F(GameEntities, EveryViewFrameFieldIsRestored)
{
    EXPECT_EQ("", RoundTripLosses<View>(
                      kSaveCmp_Views, [](Game &running) { return std::vector<View *>{&running.Views[kFramedView]}; },
                      [](View &view)
                      {
                          view.LoopCount = static_cast<int>(view.Loops.size());
                          for (ViewLoop &loop : view.Loops)
                              loop.FrameCount = static_cast<int>(loop.Frames.size());
                      }));
    ExpectDefinitionAsMade();
}

// The same for every dialog, by DialogDef's rows: the saved fields are its options' (DialogOptionDef's rows). The save
// holds an option's text only while its flags have DFLG_TEXTSET, which the engine sets whenever the text differs from
// the definition's (Dialog.SetOptionText): the altered option gets the flag, as the engine would give it.
TEST_F(GameEntities, EveryDialogOptionFieldIsRestored)
{
    EXPECT_EQ("", (RoundTripPartsLosses<Dialog, DialogDef, void>(
                      kSaveCmp_Dialogs,
                      [](Game &running)
                      {
                          std::vector<Dialog *> dialogs;
                          for (Dialog &dialog : running.Dialogs)
                              dialogs.push_back(&dialog);
                          return dialogs;
                      },
                      [](Dialog &dialog)
                      {
                          for (DialogOption &option : dialog.Options)
                              option.Flags |= DFLG_TEXTSET;
                      })));
    ExpectDefinitionAsMade();
}

// Every saved field of the play state of every dialog (DialogState's rows: the custom property values set during play)
// comes back from a save into a game started again; DialogDef's rows are the test above.
TEST_F(GameEntities, EveryDialogStateFieldIsRestored)
{
    Game &game = Game::Current();
    std::vector<Dialog> expected;
    for (Dialog &dialog : game.Dialogs)
    {
        const Dialog started = dialog;
        AlterFields<DialogState>(dialog, FieldRole::Saved);
        EXPECT_FALSE(DiffFields<DialogState>(started, dialog).empty()) << "the dialog has no saved field to alter";
        expected.push_back(dialog);
    }
    ASSERT_FALSE(expected.empty());
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Dialogs, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_Dialogs);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ASSERT_EQ(expected.size(), game.Dialogs.size());
    std::string lost;
    for (size_t i = 0; i < expected.size(); ++i)
    {
        for (const String &line : DiffFields<DialogState>(expected[i], game.Dialogs[i]))
            lost += "dialog " + std::to_string(i) + ": " + line.GetCStr() + "\n";
    }
    EXPECT_EQ("", lost);
    ExpectDefinitionAsMade();
}

// The same for every audio type (AudioClipTypeDef's rows)
TEST_F(GameEntities, EveryAudioTypeFieldIsRestored)
{
    EXPECT_EQ("", RoundTripLosses<AudioClipType>(kSaveCmp_Audio,
                                                 [](Game &running)
                                                 {
                                                     std::vector<AudioClipType *> types;
                                                     for (AudioClipType &type : running.AudioClipTypes)
                                                         types.push_back(&type);
                                                     return types;
                                                 }));
    ExpectDefinitionAsMade();
}

// The saved options, the player character, the dialog bullet, the inventory cursor's hotspot marker and the default
// lip-sync frame come back from a save into the live values of a game started again
TEST_F(GameEntities, GameOptionsAndValuesComeBackFromASave)
{
    Game &game = Game::Current();
    SetGameOption(OPT_PORTRAITSIDE, PORTRAIT_ALTERNATE);
    SetGameOption(OPT_DIALOGGAP, 9);
    SetGameOption(OPT_LIPSYNCTEXT, 0);
    DialogOptions_SetBulletGraphic(65);
    Game_SetInventoryCursorHotspotGraphic(66);
    Game_SetInventoryCursorHotspotColor(0x00010203);
    Game_SetInventoryCursorHotspotCrossColor(0x00040506);
    ASSERT_LT(game.DisplayedRoom, 0); // no room is loaded: the new player stays where it is
    Character_SetAsPlayer(&game.Characters[2]);
    game.DefaultLipSyncFrame = 7; // no script function sets it: only a restore writes it
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;

    RestartGame();
    HSaveError err = Restore(saved, kSaveCmp_GameState);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(PORTRAIT_ALTERNATE, GetGameOption(OPT_PORTRAITSIDE));
    EXPECT_EQ(9, GetGameOption(OPT_DIALOGGAP));
    EXPECT_EQ(0, GetGameOption(OPT_LIPSYNCTEXT));
    EXPECT_EQ(1, GetGameOption(OPT_DIALOGNUMBERED));
    EXPECT_EQ(65, DialogOptions_GetBulletGraphic());
    EXPECT_EQ(66, Game_GetInventoryCursorHotspotGraphic());
    EXPECT_EQ(0x00010203, Game_GetInventoryCursorHotspotColor());
    EXPECT_EQ(0x00040506, Game_GetInventoryCursorHotspotCrossColor());
    EXPECT_EQ(2, game.PlayerCharacterID);
    EXPECT_EQ(7, game.DefaultLipSyncFrame);
    ExpectDefinitionAsMade();
}

// The game file's global speech animation delay holds a flag and a delay: at start a value of 0 or more is the delay,
// with the option on (1); a negative value -v is the delay v - 1, with the option off (0)
// (StartGameValues). The live option changes, the definition keeps the value of the game file.
TEST_F(GameEntities, GlobalSpeechAnimationDelayIsSplitAtStart)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    struct Case
    {
        int Loaded;
        int Delay;
        int Option;
    };
    for (const Case &c : {Case{5, 5, 1}, Case{0, 0, 1}, Case{-3, 2, 0}})
    {
        SCOPED_TRACE(testing::Message() << "loaded " << c.Loaded);
        pool.Reset();
        MakeDefinition(Definition());
        Definition().Options[OPT_GLOBALTALKANIMSPD] = c.Loaded;
        StartGame();
        FinishStart();
        EXPECT_EQ(c.Delay, game.Play.GlobalSpeechAnimationDelay);
        EXPECT_EQ(c.Option, GetGameOption(OPT_GLOBALTALKANIMSPD));
        EXPECT_EQ(c.Loaded, game_def.Options[OPT_GLOBALTALKANIMSPD]);
    }
}

namespace
{

// A value as the field table prints it, with each run of more than three equal items of a list ("[a, b, ...]") written
// once with its count: "[0 x200]". Another value is returned as it is.
std::string CollapseRuns(const std::string &value)
{
    if (value.size() < 2 || value.front() != '[' || value.back() != ']')
        return value;
    // the items, split at the commas of the list's own level
    std::vector<std::string> items;
    int depth = 0;
    bool quoted = false;
    size_t from = 1;
    for (size_t i = 1; i + 1 < value.size(); ++i)
    {
        const char c = value[i];
        if (c == '"')
            quoted = !quoted;
        else if (quoted)
            continue;
        else if (c == '[' || c == '{' || c == '(')
            depth++;
        else if (c == ']' || c == '}' || c == ')')
            depth--;
        else if (c == ',' && depth == 0)
        {
            items.push_back(value.substr(from, i - from));
            from = i + 2; // past ", "
        }
    }
    if (from < value.size() - 1)
        items.push_back(value.substr(from, value.size() - 1 - from));

    std::string text = "[";
    for (size_t i = 0; i < items.size();)
    {
        size_t run = 1;
        while (i + run < items.size() && items[i + run] == items[i])
            run++;
        if (text.size() > 1)
            text += ", ";
        if (run > 3)
        {
            text += items[i] + " x" + std::to_string(run);
        }
        else
        {
            for (size_t k = 0; k < run; ++k)
                text += (k > 0 ? ", " : "") + items[i];
        }
        i += run;
    }
    return text + "]";
}

// The fields of an object by the rows of T's table, one line each, as PrintFields prints them ("Name: value") after a
// prefix, the lists' runs collapsed (CollapseRuns); the opaque fields are left out, as PrintFields leaves them
template <typename T>
std::string FieldLines(const T &object, const std::string &prefix = std::string())
{
    std::string text;
    for (const FieldRow<T> &row : T::Fields())
    {
        if (row.Role == FieldRole::Opaque)
            continue;
        text += prefix + row.Name + ": " + CollapseRuns(row.Ops->Print(row.Address(object)).GetCStr()) + "\n";
    }
    return text;
}

// The fields of a game state, one line each (FieldLines)
std::string StateLines(const GameState &play)
{
    return FieldLines(play);
}

// The game's values that a start gives besides its game state, one line each: every field of every character by the
// tables of its definition and its play state ("1 Loop: 0"), the options and the palette as lists, the runs collapsed
// (CollapseRuns), the pause level, the pop-up GUI, the displayed room and the game's error text
std::string StartedGameLines(const Game &game)
{
    std::string text;
    for (size_t i = 0; i < game.Characters.size(); ++i)
    {
        const std::string prefix = std::to_string(i) + " ";
        text += FieldLines<CharacterDef>(game.Characters[i], prefix);
        text += FieldLines<CharacterState>(game.Characters[i], prefix);
    }
    std::string options = "[";
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
        options += (opt > 0 ? ", " : "") + std::to_string(game.Options[opt]);
    text += "Options: " + CollapseRuns(options + "]") + "\n";
    std::string palette = "[";
    for (int i = 0; i < 256; ++i)
    {
        const RGB &rgb = game.Palette[i];
        palette += (i > 0 ? ", (" : "(") + std::to_string(rgb.r) + ", " + std::to_string(rgb.g) + ", " +
                   std::to_string(rgb.b) + ")";
    }
    text += "Palette: " + CollapseRuns(palette + "]") + "\n";
    text += "Paused: " + std::to_string(game.Paused) + "\n";
    text += "IfacePopped: " + std::to_string(game.IfacePopped) + "\n";
    text += "DisplayedRoom: " + std::to_string(game.DisplayedRoom) + "\n";
    text += std::string("GameErrorText: ") + game.Play.GetGameErrorText().GetCStr() + "\n";
    return text;
}

// The room context's values that a game's start gives (SetStartingRoomValues), one line each
std::string RoomStartLines(const Room &room)
{
    std::string walkable;
    for (char on : room.WalkableAreasOn)
        walkable += std::to_string(static_cast<int>(on));
    std::string masks;
    for (bool modified : room.MaskModified)
        masks += modified ? '1' : '0';
    return "LoadedSize: " + std::to_string(room.LoadedWidth) + "x" + std::to_string(room.LoadedHeight) +
           "\nScriptFinished: " + std::to_string(room.ScriptFinished) +
           "\nAnimBackgroundDelay: " + std::to_string(room.AnimBackgroundDelay) +
           "\nBgFrame: " + std::to_string(room.BgFrame) + "\nBgFrameLocked: " + std::to_string(room.BgFrameLocked) +
           "\nWalkableAreasOn: " + walkable + "\nEnteredAt: " + std::to_string(room.EnteredAtX) + "," +
           std::to_string(room.EnteredAtY) + "," + std::to_string(room.EnteredEdge) +
           "\nBgModified: " + std::to_string(room.BgModified.size()) + "\nMaskModified: " + masks + "\n";
}

// The values of a game that have no table, one line each: the options, the palette, the values that the script
// changes, the pause, the pop-up GUI, the displayed room, the fields of GuiField of each GUI and its controls
std::string GameValueLines(const Game &game)
{
    std::string text;
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
        text += "Options[" + std::to_string(opt) + "]: " + std::to_string(game.Options[opt]) + "\n";
    for (int i = 0; i < 256; ++i)
    {
        const RGB &rgb = game.Palette[i];
        text += "Palette[" + std::to_string(i) + "]: " + std::to_string(rgb.r) + "," + std::to_string(rgb.g) + "," +
                std::to_string(rgb.b) + "\n";
    }
    text += "PlayerCharacterID: " + std::to_string(game.PlayerCharacterID) + "\n";
    text += "DialogBulletSprite: " + std::to_string(game.DialogBulletSprite) + "\n";
    text += "InventoryCursorHotspot: " + std::to_string(game.InventoryCursorHotspotSprite) + "," +
            std::to_string(game.InventoryCursorHotspotColor) + "," +
            std::to_string(game.InventoryCursorHotspotCrossColor) + "\n";
    text += "DefaultLipSyncFrame: " + std::to_string(game.DefaultLipSyncFrame) + "\n";
    text += "Paused: " + std::to_string(game.Paused) + "\n";
    text += "IfacePopped: " + std::to_string(game.IfacePopped) + "\n";
    text += "DisplayedRoom: " + std::to_string(game.DisplayedRoom) + "\n";
    for (int g = 0; g < static_cast<int>(game.Guis.size()); ++g)
    {
        text += "GUI " + std::to_string(g) + ":";
        for (int value : GuiFieldValues(game, g))
            text += " " + std::to_string(value);
        text += "\n";
    }
    return text;
}

// The lines in which two lists of elements differ by the table of T (DiffFields), each with the element's name
template <typename T, typename List>
void DiffElements(const std::string &name, const List &a, const List &b, bool with_derived, std::string &out)
{
    if (a.size() != b.size())
    {
        out += name + ": " + std::to_string(a.size()) + " items != " + std::to_string(b.size()) + " items\n";
        return;
    }
    for (size_t i = 0; i < a.size(); ++i)
    {
        for (const String &line : DiffFields<T>(a[i], b[i], with_derived))
            out += name + " " + std::to_string(i) + ": " + line.GetCStr() + "\n";
    }
}

// The lines in which two texts of "Name: value" lines differ, each "a line != b line"
std::string DiffLines(const std::string &a, const std::string &b)
{
    std::istringstream in_a(a);
    std::istringstream in_b(b);
    std::string out;
    std::string line_a;
    std::string line_b;
    while (true)
    {
        const bool has_a = static_cast<bool>(std::getline(in_a, line_a));
        const bool has_b = static_cast<bool>(std::getline(in_b, line_b));
        if (!has_a && !has_b)
            break;
        if (!has_a || !has_b || line_a != line_b)
            out += (has_a ? line_a : "(none)") + " != " + (has_b ? line_b : "(none)") + "\n";
    }
    return out;
}

// The fields in which two games differ, one line each: their game states, their characters, inventory items, dialogs,
// mouse cursors, views, audio clip types and audio clips by the tables of their parts (DiffFields; the derived fields
// unless with_derived is false), their values that have no table (GameValueLines). Empty if the games are equal.
std::string DiffGames(const Game &a, const Game &b, bool with_derived = true)
{
    std::string out;
    for (const String &line : DiffFields(a.Play, b.Play, with_derived))
        out += std::string("Play: ") + line.GetCStr() + "\n";
    DiffElements<CharacterDef>("character", a.Characters, b.Characters, with_derived, out);
    DiffElements<CharacterState>("character", a.Characters, b.Characters, with_derived, out);
    DiffElements<InventoryItemDef>("item", a.InventoryItems, b.InventoryItems, with_derived, out);
    DiffElements<InventoryItemState>("item", a.InventoryItems, b.InventoryItems, with_derived, out);
    DiffElements<DialogDef>("dialog", a.Dialogs, b.Dialogs, with_derived, out);
    DiffElements<DialogState>("dialog", a.Dialogs, b.Dialogs, with_derived, out);
    DiffElements<MouseCursorDef>("cursor", a.MouseCursors, b.MouseCursors, with_derived, out);
    DiffElements<ViewDef>("view", a.Views, b.Views, with_derived, out);
    DiffElements<AudioClipTypeDef>("audio type", a.AudioClipTypes, b.AudioClipTypes, with_derived, out);
    DiffElements<AudioClipDef>("audio clip", a.AudioClips, b.AudioClips, with_derived, out);
    DiffElements<AudioClipState>("audio clip", a.AudioClips, b.AudioClips, with_derived, out);
    out += DiffLines(GameValueLines(a), GameValueLines(b));
    return out;
}

// The number of the script system's symbols (simp), the removed ones included: what a start may not add to
size_t SymbolCount()
{
    size_t count = 0;
    while (simp.GetByIndex(static_cast<uint32_t>(count)))
        count++;
    return count;
}

// Each of the game's static script objects is registered in the managed pool (pool) at its address in the game, by the
// handle that the game's Handles hold: the characters, the dialogs, the GUIs and their controls (the controls of the
// game's own lists), the inventory items, the audio clips and channels, the room entities; the player's handle is the
// player character's. The game must be the current one.
void ExpectHandlesResolveInGame(Game &game)
{
    ASSERT_EQ(&game, &Game::Current());
    const GameDef &game_def = game.Def();
    auto expect_at = [](const char *kind, size_t i, int handle, const void *address)
    {
        EXPECT_EQ(address, pool.HandleToAddress(handle)) << kind << " " << i << ", handle " << handle;
        EXPECT_EQ(handle, pool.AddressToHandle(const_cast<void *>(address))) << kind << " " << i;
    };
    for (int i = 0; i < game_def.CharacterCount; ++i)
        expect_at("character", i, game.Handles.Characters[i], &game.Characters[i]);
    for (int i = 0; i < game_def.DialogCount; ++i)
        expect_at("dialog", i, game.Handles.Dialogs[i], &game.ScDialogs[i]);
    for (int i = 0; i < game_def.InventoryItemCount; ++i)
        expect_at("item", i, game.Handles.InvItems[i], &game.ScInvItems[i]);
    for (size_t i = 0; i < game.AudioClips.size(); ++i)
        expect_at("audio clip", i, game.Handles.AudioClips[i], &game.AudioClips[i]);
    for (int i = 0; i < game_def.GuiCount; ++i)
    {
        expect_at("GUI", i, game.Handles.Guis[i], &game.ScGuis[i]);
        const GUIMain &gui = game.Guis[i];
        for (int c = 0; c < gui.GetControlCount(); ++c)
        {
            EXPECT_TRUE(IsControlOf(game, gui.GetControl(c))) << "GUI " << i << " control " << c;
            expect_at("GUI control", static_cast<size_t>(i) * 100 + static_cast<size_t>(c),
                      game.Handles.GuiControls[i][c], gui.GetControl(c));
        }
    }
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        expect_at("hotspot", i, game.Handles.Hotspots[i], &game.ScHotspots[i]);
    for (int i = 0; i < MAX_ROOM_OBJECTS; ++i)
        expect_at("object", i, game.Handles.Objects[i], &game.ScObjects[i]);
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        expect_at("region", i, game.Handles.Regions[i], &game.ScRegions[i]);
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
        expect_at("walkable area", i, game.Handles.WalkableAreas[i], &game.ScWalkableAreas[i]);
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        expect_at("walk-behind", i, game.Handles.WalkBehinds[i], &game.ScWalkBehinds[i]);
    for (int i = 0; i < game.CompatGameChannelCount; ++i)
        EXPECT_GT(pool.AddressToHandle(&game.ScAudioChannels[i]), 0) << "audio channel " << i;
    ASSERT_GE(game.PlayerCharacterID, 0);
    EXPECT_EQ(&game.Characters[game.PlayerCharacterID], game.PlayerChar);
    EXPECT_EQ(game.Handles.Characters[game.PlayerCharacterID], game.ScPlayerCharPtr);
}

// The game state that the start leaves in the fixture's game (FinishStart): what a new game has at its start. A
// change of a member initializer of GameState, or of a value the start gives, changes this text.
constexpr const char kStartedGameState[] = R"(UsedMode: 0
UserInterfaceDisabledCount: 0
GlobalScriptTimer: -1
DebugMode: 1
MessageTimeLeft: -1
UsedInventory: 0
TextReadingSpeed: 15
GlobalSpeechAnimationDelay: 5
InventoryItemWidth: 40
InventoryItemHeight: 22
TextShadowColor: -16777216
SwapPortraitSide: 0
SpeechTextWindowGui: -1
FollowingRoomDelay: 150
SkipDisplay: 3
NoMultiLoopRepeat: 0
InventoryActivated: 0
NoTextBackgroundWhenVoice: 0
MaxDialogOptionWidth: 180
NoHighColorFadeIn: 0
BackgroundSpeechGameSpeed: 0
KeepBackgroundSpeechOnDisplay: 0
UnfactorSpeechFromTextLength: 0
SpeechMusicDrop: 60
RunningCutsceneSkipStyle: 0
FastForward: 0
GameSpeedModifier: 0
PreviousGameData: 0
ReplayHotkeyUnused: -1
DialogOptionsPaddingX: 3
DialogOptionsPaddingY: 0
NarratorSpeech: 1
LipSyncSpeed: 15
SpeechAnimationStopTimeMargin: 10
DisableAntialiasing: 0
TextReadingSpeedModifier: 0
TextAlignment: 1
SpeechBubbleWidth: 100
MinDialogOptionWidth: 0
DisableDialogParser: 0
TopBarBackColor: -11513776
TopBarTextColor: -16777216
TopBarBorderColor: -11513776
TopBarBorderWidth: 1
TopBarY: 25
ScreenshotWidth: 160
ScreenshotHeight: 100
TopBarFont: -1
SpeechTextAlignment: 2
AutoUseWalkToPoints: 1
GreyOutInventory: 0
SpeechSkipKey: 0
AbortKey: 324
FadeColorRed: 0
FadeColorGreen: 0
FadeColorBlue: 0
ShowSingleDialogOption: 0
KeepScreenDuringInstantTransition: 0
ReadDialogOptionColor: -1
DialogRequestResult: 0
IsSpeechCustomPortraitPlacement: 0
SpeechPortraitOffsetX: 0
SpeechPortraitY: 0
SpeechDisplayPostTimeMs: 0
DialogOptionsHighlightColor: -176
PlayerRegionID: 0
CheckInteractionOnly: 0
BgAnimWait: 0
WaitCounter: 0
WaitSkippedBy: 0
WaitSkippedByData: 0
MouseBounds: (0, 0)-(-1, -1)
FadeEffect: 0
AudioMasterVolume: 100
ScreenFlip: 0
SpeechVoiceMode: 1
SpeechSkipStyle: 31
AlwaysWaitForSpeechText: 0
SpeechOverlayZOrder: 2147483647
SpeechVolume: 255
NormalFont: 0
SpeechFont: 1
StandardGuiTextHeight: 1
WaitSkipType: 0
SwapPortraitLastCharacter: -1
SwapPortraitLastLastCharacter: -1
ConversationDepth: 0
ScreenTint: -1
ParsedWords: []
BadParsedWord: ""
IsMouseInputEnabled: 1
IsMouseCursorShown: 1
ShakeScreenDelay: 0
ShakeScreenAmount: 0
ShakeScreenLength: 0
AmbientTintRed: 0
AmbientTintGreen: 0
AmbientTintBlue: 0
AmbientTintLevel: 0
AmbientTintLight: 0
IsAmbientTintEnabled: 0
SkipUntilCharacterStops: -1
LastNamedLocation: (0, -1)
LocationNameSaveCursor: (0, -1)
RestoreCursorModeTo: -1
RestoreCursorImageTo: -1
CrossfadingOutChannel: 0
CrossfadeStep: 0
CrossfadeOutVolumePerStep: 0
CrossfadeInitialVolumeOut: 0
CrossfadingInChannel: 0
CrossfadeInVolumePerStep: 0
CrossfadeFinalVolumeIn: 0
NewMusicQueueSize: 0
NewMusicQueue: [{audioClipIndex: -1, priority: 0, repeat: 0} x10]
LastParserEntry: [0 x200]
GameName: ""
GroundLevelAreasDisabled: 0
NextScreenTransition: -1
TemporarilyTurnedOffCharacter: -1
GuiDrawOrder: []
DoOnceTokens: []
MinimumTextDisplayTimeMs: 1000
IgnoreUserInputAfterTextTimeoutMs: 500
DefaultAudioTypeVolumes: [-1, -1, -1]
DialogOptionsGuiX: -1
DialogOptionsGuiY: -1
DialogOptionsTextAlignment: 1
DialogOptionsFont: -2
DialogOptionsZOrder: 2147483647
FaceDirectionRatio: 1
HasSpeechVoice: 0
IsSpeechVoiceBlocking: 0
IsSpeechInPostState: 0
OverlayCount: 0
CompleteOverlayID: 0
TextOverlayID: 0
SpeechTextScriptHandle: 0
SpeechPortraitScriptHandle: 0
ShakeScreenOffsetY: 0
GameErrorText: ""
RBSwitches: [0, 1 x4]
ScreenShaderID: 0
ScreenShaderHandle: 0
CursorShaderID: 0
CursorShaderHandle: 0
IgnoreUserInputUntilTime: 0
ScriptTimers: {}
)";

// The fields in which the game state after the start (FinishStart) differs from a new GameState (DiffFields, "Name:
// new != started"), in the fixture's game: the values that the game, the configuration and the fonts (font 0's height,
// 0 here) decide, which a start from the definition still has to give. A value of the game that equals the initializer in this game is not listed
// (GameName, ShowSingleDialogOption, FaceDirectionRatio), nor is one that only the configuration's accessibility
// options change, which the fixture leaves unset (TextReadingSpeed, MinimumTextDisplayTimeMs, SpeechVoiceMode,
// SkipDisplay).
constexpr const char kStartedGameStateFromTheGame[] = R"(DebugMode: 0 != 1
GlobalSpeechAnimationDelay: 0 != 5
TextShadowColor: 0 != -16777216
SpeechTextWindowGui: 0 != -1
NarratorSpeech: 0 != 1
TopBarBackColor: 0 != -11513776
TopBarTextColor: 0 != -16777216
TopBarBorderColor: 0 != -11513776
DialogOptionsHighlightColor: 0 != -176
SpeechSkipStyle: 0 != 31
StandardGuiTextHeight: 0 != 1
DefaultAudioTypeVolumes: [] != [-1, -1, -1]
RBSwitches: [0, 0, 0, 0, 0] != [0, 1, 1, 1, 1]
)";

// The game's values besides its game state after the start of the game of MakeStartDefinition (StartedGameLines)
constexpr const char kStartedGame[] = R"(0 NormalView: 0
0 SpeechView: 0
0 View: 0
0 Room: 0
0 X: 0
0 Y: 0
0 Flags: 0
0 IdleView: 0
0 IdleDelay: 0
0 Opacity: 255
0 Baseline: -1
0 SpeechColor: 0
0 ThinkView: 0
0 BlinkView: 0
0 WalkSpeedY: 0
0 SpeechAnimationDelay: 0
0 IdleAnimationDelay: 0
0 BlockingX: 0
0 BlockingY: 0
0 BlockingWidth: 0
0 BlockingHeight: 0
0 ID: 0
0 WalkSpeedX: 0
0 AnimationDelay: 0
0 InventoryQuantity: {}
0 ScriptName: "cPerson0"
0 Name: "Person 0"
0 Interactions: [""]
0 BlendMode: 0
0 GraphicAnchor: (0.5, 1)
0 GraphicOffset: (0, 0)
0 Properties: {}
0 Events: ["", "", ""]
0 Graphic: {TintRed: 0, TintGreen: 0, TintBlue: 0, TintLevel: 0, TintLight: 0, Scale: 1, Rotation: 0, Pivot: (0.5, 0.5), PivotOffset: (0, 0), ShaderID: 0, ShaderHandle: 0, SpriteWidth: 0, SpriteHeight: 0, Width: 0, Height: 0}
0 ViewAnim: {Loop: 0, Frame: 0, AnimWait: 0, Anim: {Flow: {Flow: -1, InitialDirection: 0, Direction: 0}, Delay: 0, AudioVolume: 100}}
0 Move: {MoveListID: 0, MoveListHandle: 0}
0 FrameSound: {AnimationVolume: 100, AudioPanning: 0, AudioSpeed: 1000}
0 PreviousRoom: -1
0 IdleTimeLeft: 0
0 ActiveInventory: -1
0 BlinkInterval: 140
0 BlinkTimer: 140
0 BlinkFrame: 0
0 Z: 0
0 WalkWait: -1
0 WalkWaitCounter: 0
0 ViewOffset: (0, 0)
0 ViewAnchor: (0.5, 1)
0 EffectiveOffset: (0, 0)
0 EffectiveAnchor: (0.5, 1)
0 FrameOffsetX: 0
0 FrameOffsetY: 0
0 FullStepX: 30000
0 FullStepY: 0
0 ProcessIdleThisTime: 0
0 SlowMoveCounter: 0
0 WalkAnimWait: 0
0 Following: -1
0 FollowDistance: 0
0 FollowEagerness: 0
0 Inventory: []
0 FaceDirectionRatio: 0
0 RuntimeFlags: 0
0 Turns: 0
0 PropertyOverrides: {}
0 SteerDirection: (0, 0)
0 SteerAsked: 0
0 SteerRemainder: (0, 0)
0 SteerNudgeSide: 0
0 SteerBlocked: 0
0 OffsetScale: 1
1 NormalView: 0
1 SpeechView: 0
1 View: -1
1 Room: 0
1 X: 0
1 Y: 0
1 Flags: 0
1 IdleView: 0
1 IdleDelay: 0
1 Opacity: 255
1 Baseline: -1
1 SpeechColor: 0
1 ThinkView: 0
1 BlinkView: 0
1 WalkSpeedY: 0
1 SpeechAnimationDelay: 0
1 IdleAnimationDelay: 0
1 BlockingX: 0
1 BlockingY: 0
1 BlockingWidth: 0
1 BlockingHeight: 0
1 ID: 1
1 WalkSpeedX: 0
1 AnimationDelay: 0
1 InventoryQuantity: {0: 1, 2: 1}
1 ScriptName: "cPerson1"
1 Name: "Person 1"
1 Interactions: [""]
1 BlendMode: 0
1 GraphicAnchor: (0.5, 1)
1 GraphicOffset: (0, 0)
1 Properties: {"Color": "red", "Weight": "11"}
1 Events: ["", "", ""]
1 Graphic: {TintRed: 0, TintGreen: 0, TintBlue: 0, TintLevel: 0, TintLight: 0, Scale: 1, Rotation: 0, Pivot: (0.5, 0.5), PivotOffset: (0, 0), ShaderID: 0, ShaderHandle: 0, SpriteWidth: 0, SpriteHeight: 0, Width: 0, Height: 0}
1 ViewAnim: {Loop: 0, Frame: 0, AnimWait: 0, Anim: {Flow: {Flow: -1, InitialDirection: 0, Direction: 0}, Delay: 0, AudioVolume: 100}}
1 Move: {MoveListID: 0, MoveListHandle: 0}
1 FrameSound: {AnimationVolume: 100, AudioPanning: 0, AudioSpeed: 1000}
1 PreviousRoom: -1
1 IdleTimeLeft: 0
1 ActiveInventory: -1
1 BlinkInterval: 140
1 BlinkTimer: 140
1 BlinkFrame: 0
1 Z: 0
1 WalkWait: -1
1 WalkWaitCounter: 0
1 ViewOffset: (0, 0)
1 ViewAnchor: (0.5, 1)
1 EffectiveOffset: (0, 0)
1 EffectiveAnchor: (0.5, 1)
1 FrameOffsetX: 0
1 FrameOffsetY: 0
1 FullStepX: 30000
1 FullStepY: 0
1 ProcessIdleThisTime: 0
1 SlowMoveCounter: 0
1 WalkAnimWait: 0
1 Following: -1
1 FollowDistance: 0
1 FollowEagerness: 0
1 Inventory: [0, 2]
1 FaceDirectionRatio: 0
1 RuntimeFlags: 0
1 Turns: 0
1 PropertyOverrides: {}
1 SteerDirection: (0, 0)
1 SteerAsked: 0
1 SteerRemainder: (0, 0)
1 SteerNudgeSide: 0
1 SteerBlocked: 0
1 OffsetScale: 1
2 NormalView: 0
2 SpeechView: 0
2 View: 1
2 Room: 0
2 X: 0
2 Y: 0
2 Flags: 0
2 IdleView: 0
2 IdleDelay: 7
2 Opacity: 255
2 Baseline: -1
2 SpeechColor: 0
2 ThinkView: 0
2 BlinkView: 0
2 WalkSpeedY: 0
2 SpeechAnimationDelay: 0
2 IdleAnimationDelay: 0
2 BlockingX: 0
2 BlockingY: 0
2 BlockingWidth: 0
2 BlockingHeight: 0
2 ID: 2
2 WalkSpeedX: 0
2 AnimationDelay: 0
2 InventoryQuantity: {}
2 ScriptName: "cPerson2"
2 Name: "Person 2"
2 Interactions: [""]
2 BlendMode: 0
2 GraphicAnchor: (0.5, 1)
2 GraphicOffset: (0, 0)
2 Properties: {}
2 Events: ["", "", ""]
2 Graphic: {TintRed: 0, TintGreen: 0, TintBlue: 0, TintLevel: 0, TintLight: 0, Scale: 1, Rotation: 0, Pivot: (0.5, 0.5), PivotOffset: (0, 0), ShaderID: 0, ShaderHandle: 0, SpriteWidth: 0, SpriteHeight: 0, Width: 0, Height: 0}
2 ViewAnim: {Loop: 1, Frame: 0, AnimWait: 0, Anim: {Flow: {Flow: -1, InitialDirection: 0, Direction: 0}, Delay: 0, AudioVolume: 100}}
2 Move: {MoveListID: 0, MoveListHandle: 0}
2 FrameSound: {AnimationVolume: 100, AudioPanning: 0, AudioSpeed: 1000}
2 PreviousRoom: -1
2 IdleTimeLeft: 7
2 ActiveInventory: -1
2 BlinkInterval: 140
2 BlinkTimer: 140
2 BlinkFrame: 0
2 Z: 0
2 WalkWait: -1
2 WalkWaitCounter: 0
2 ViewOffset: (0, 0)
2 ViewAnchor: (0.5, 1)
2 EffectiveOffset: (0, 0)
2 EffectiveAnchor: (0.5, 1)
2 FrameOffsetX: 0
2 FrameOffsetY: 0
2 FullStepX: 30000
2 FullStepY: 0
2 ProcessIdleThisTime: 0
2 SlowMoveCounter: 0
2 WalkAnimWait: 0
2 Following: -1
2 FollowDistance: 0
2 FollowEagerness: 0
2 Inventory: []
2 FaceDirectionRatio: 0
2 RuntimeFlags: 0
2 Turns: 0
2 PropertyOverrides: {}
2 SteerDirection: (0, 0)
2 SteerAsked: 0
2 SteerRemainder: (0, 0)
2 SteerNudgeSide: 0
2 SteerBlocked: 0
2 OffsetScale: 1
Options: [1, 0 x21, 1, 0 x8, 1, 0 x67, 1]
Palette: [(10, 20, 30) x16, (0, 0, 0) x224, (1, 2, 3) x16]
Paused: 0
IfacePopped: -1
DisplayedRoom: -10
GameErrorText: Something went wrong
)";

} // namespace

// The whole game state after the start (FinishStart), field by field, against the text kept above.
// IgnoreUserInputUntilTime (a point in real time) is given a fixed value before the print.
TEST_F(GameEntities, StartedGameStateIsAsPinned)
{
    Game &game = Game::Current();
    FinishStart();
    game.Play.IgnoreUserInputUntilTime = {};
    EXPECT_EQ(kStartedGameState, StateLines(game.Play));
}

// A new GameState is the started one but for the values that the game and the configuration decide: the member
// initializers hold the constants of a new game. IgnoreUserInputUntilTime (the clock) is made equal.
TEST_F(GameEntities, NewGameStateDiffersFromTheStartedOneByTheGame)
{
    Game &game = Game::Current();
    FinishStart();
    GameState fresh;
    fresh.IgnoreUserInputUntilTime = game.Play.IgnoreUserInputUntilTime;
    std::string lines;
    for (const String &line : DiffFields(fresh, game.Play))
        lines += std::string(line.GetCStr()) + "\n";
    EXPECT_EQ(kStartedGameStateFromTheGame, lines);
}

// The game's values besides its game state after the start, in a game whose definition gives the start more to do
// (MakeStartDefinition), against the text kept above
TEST_F(GameEntities, StartedGameIsAsPinned)
{
    Game &game = Game::Current();
    pool.Reset();
    MakeStartDefinition(Definition());
    StartGame();
    FinishStart();
    EXPECT_EQ(kStartedGame, StartedGameLines(game));
}

// A start reads nothing of the running game: Games on the same definition, started (StartFromDefinitions,
// StartGameValues) while another is the current one, are equal field by field, whether the current one is started
// too or has changed during play since; the current one keeps its changes
TEST_F(GameEntities, SecondGameStartsAsTheFirstDid)
{
    const EngineServices &services = EngineServices::Current();
    Game &first = Game::Current();
    pool.Reset();
    MakeStartDefinition(Definition());
    const int gui_color_depth = GUI::Context.GameColorDepth;
    GUI::Context.GameColorDepth = 32;
    auto start = [&services](Game &game)
    {
        StartFromDefinitions(game);
        StartGameValues(game, services.Config, false);
    };
    // the two games have the same fields: the game state, the characters by the tables of their parts, the options
    auto expect_same = [](const Game &a, const Game &b)
    {
        EXPECT_EQ(std::vector<String>(), DiffFields(a.Play, b.Play));
        ASSERT_EQ(a.Characters.size(), b.Characters.size());
        for (size_t i = 0; i < a.Characters.size(); ++i)
        {
            EXPECT_EQ(std::vector<String>(),
                      (DiffParts<CharacterDef, CharacterState>(a.Characters[i], b.Characters[i])))
                << "character " << i;
        }
        EXPECT_TRUE(std::equal(std::begin(a.Options), std::end(a.Options), std::begin(b.Options)));
        // the palette, the pause level, the pop-up GUI, the displayed room and the error text too
        EXPECT_EQ(StartedGameLines(a), StartedGameLines(b));
    };
    start(first);

    Game second(Definition());
    start(second);
    EXPECT_EQ(&first, &Game::Current());
    expect_same(first, second);

    // the first game during play
    AlterFields(first.Play, FieldRole::Saved);
    AlterFields(first.Play, FieldRole::Transient);
    for (Character &ch : first.Characters)
    {
        AlterParts<CharacterDef, CharacterState>(ch, FieldRole::Saved);
        AlterParts<CharacterDef, CharacterState>(ch, FieldRole::FromDefinition);
    }
    for (int &option : first.Options)
        option += 2;
    first.Palette[0].r = 33;
    first.Paused = 2;
    first.IfacePopped = 1;
    first.DisplayedRoom = 4;
    const std::string played_state = StateLines(first.Play);
    const std::string played_lines = StartedGameLines(first);
    ASSERT_NE(StartedGameLines(second), played_lines);

    Game third(Definition());
    start(third);
    GUI::Context.GameColorDepth = gui_color_depth;
    EXPECT_EQ(&first, &Game::Current());
    expect_same(second, third);
    EXPECT_EQ(played_state, StateLines(first.Play));
    EXPECT_EQ(played_lines, StartedGameLines(first));
}

// A started game's items, cursors, view frames, dialog options, audio types, options and values are its definition's:
// what a live copy of each must start as
TEST_F(GameEntities, StartedGameTakesTheDefinitions)
{
    ExpectStartedFromTheDefinitions();
    ExpectDefinitionAsMade();
}

// The script functions of a GUI and of each type of control write the live GUI and controls: they give back what was
// set, the other GUI and its controls keep the definitions' values, and the definitions keep theirs
TEST_F(GameEntities, GuiSettersWriteTheLiveGuisAndControls)
{
    SetGuiValues(1, 200);
    ExpectGuiValues(1, 200);
    ExpectGuiTakesTheDefinition(0);
    ExpectGuiLinkedToTheLiveControls(1);
    ExpectDefinitionAsMade();
}

// The saved fields of the GUIs and of their controls come back from a save into the live GUIs and controls of a game
// started again, which stay linked to each other; the definitions keep their values
TEST_F(GameEntities, GuisComeBackFromASave)
{
    SetGuiValues(0, 200);
    SetGuiValues(1, 300);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GUI, saved, error)) << error;

    RestartGame();
    ExpectGuiTakesTheDefinition(1);
    HSaveError err = Restore(saved, kSaveCmp_GUI);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ExpectGuiValues(0, 200);
    ExpectGuiValues(1, 300);
    for (int g = 0; g < kGuiCount; ++g)
        ExpectGuiLinkedToTheLiveControls(g);
    ExpectDefinitionAsMade();
}

// A started game's GUIs point at the live controls only, also when the definition's GUIs are linked to the
// definition's controls (the GUIs are copied with their pointers, StartFromDefinitions, and linked again after,
// GUI::RebuildGUI); the definition's GUIs keep pointing at the definition's controls
TEST_F(GameEntities, StartedGuisPointAtTheLiveControlsOnly)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    GameDef &def = Definition();
    GUIRefCollection def_control_refs(def.GuiButtons, def.GuiInvWindows, def.GuiLabels, def.GuiListBoxes,
                                      def.GuiSliders, def.GuiTextBoxes);
    for (GUIMain &gui : def.Guis)
        ASSERT_TRUE(gui.RebuildArray(def_control_refs));
    pool.Reset();
    StartGame();

    for (int g = 0; g < kGuiCount; ++g)
    {
        ExpectGuiLinkedToTheLiveControls(g);
        const GUIMain &def_gui = game_def.Guis[g];
        for (int i = 0; i < def_gui.GetControlCount(); ++i)
            EXPECT_TRUE(IsControlOf(game_def, def_gui.GetControl(i))) << "GUI " << g << " control " << i;
    }
}

// unload_game keeps nothing of the game's live copies: the lists are empty, the options and values those of a game
// without a definition; the next game, started from its definition, takes the definition's values, not the changes
// that the first one made
TEST_F(GameEntities, UnloadedGameKeepsNoLiveCopies)
{
    Game &game = Game::Current();
    ScriptInvItem item1 = ItemObject(1);
    InventoryItem_SetGraphic(&item1, 91);
    Mouse_ChangeCursorGraphic(kLookCursor, 92);
    ScriptViewFrame svf(kFramedView, 1, 0);
    ViewFrame_SetGraphic(&svf, 93);
    ScriptDialog dialog0 = DialogObject(0);
    Dialog_SetOptionState(&dialog0, 1, 0);
    Game_SetAudioTypeCrossfadeSpeed(1, 94);
    SetGameOption(OPT_DIALOGGAP, 95);
    DialogOptions_SetBulletGraphic(96);
    Game_SetInventoryCursorHotspotGraphic(97);
    SetGuiValues(1, 200);

    unload_game();
    EXPECT_TRUE(game.Guis.empty());
    EXPECT_TRUE(game.GuiButtons.empty());
    EXPECT_TRUE(game.GuiLabels.empty());
    EXPECT_TRUE(game.GuiInvWindows.empty());
    EXPECT_TRUE(game.GuiListBoxes.empty());
    EXPECT_TRUE(game.GuiSliders.empty());
    EXPECT_TRUE(game.GuiTextBoxes.empty());
    EXPECT_TRUE(game.Characters.empty());
    EXPECT_TRUE(game.InventoryItems.empty());
    EXPECT_TRUE(game.MouseCursors.empty());
    EXPECT_TRUE(game.AudioClips.empty());
    EXPECT_TRUE(game.AudioClipTypes.empty());
    EXPECT_TRUE(game.Views.empty());
    EXPECT_TRUE(game.Dialogs.empty());
    EXPECT_TRUE(game.SpriteInfos.empty());
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
        EXPECT_EQ(0, game.Options[opt]) << "option " << opt;
    EXPECT_EQ(-1, game.PlayerCharacterID);
    EXPECT_EQ(0, game.DialogBulletSprite);
    EXPECT_EQ(0, game.InventoryCursorHotspotSprite);
    EXPECT_EQ(0, game.InventoryCursorHotspotColor);
    EXPECT_EQ(0, game.InventoryCursorHotspotCrossColor);
    EXPECT_EQ(0, game.DefaultLipSyncFrame);

    MakeDefinition(Definition());
    StartGame();
    ExpectStartedFromTheDefinitions();
    ExpectDefinitionAsMade();
}

// The sprite cache writes the game's live sprite table: the sprite file's sizes, a dynamic sprite made during play, the
// flag of a drawing surface acquired on it, its deletion and a game sprite deleted from the cache go there; the
// definition's table keeps the game file's flags and no sizes
TEST_F(GameEntities, SpriteCacheWritesTheLiveSpriteTable)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    StartWithSpriteFile();
    ExpectSpritesStartedWithTheFile();
    ExpectSameSpriteInfos(LoadedSpriteInfos(), game_def.SpriteInfos);

    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(24, 12, 32));
    ASSERT_GT(slot, 0);
    EXPECT_EQ(24, game.SpriteInfos[slot].Width);
    EXPECT_EQ(12, game.SpriteInfos[slot].Height);
    EXPECT_EQ(static_cast<uint32_t>(SPF_DYNAMICALLOC), game.SpriteInfos[slot].Flags);

    attach_dynsprite_surface(slot, 0);
    EXPECT_EQ(static_cast<uint32_t>(SPF_DYNAMICALLOC | SPF_SURFACEACQUIRED), game.SpriteInfos[slot].Flags);
    ExpectSameSpriteInfos(LoadedSpriteInfos(), game_def.SpriteInfos);
    on_dynsprite_surface_release(slot, false);
    EXPECT_EQ(static_cast<uint32_t>(SPF_DYNAMICALLOC), game.SpriteInfos[slot].Flags);

    free_dynamic_sprite(slot);
    EXPECT_FALSE(game.SpriteInfos[slot].IsValid());
    EXPECT_EQ(0u, game.SpriteInfos[slot].Flags);

    EngineServices::Current().Sprites.DeleteSprite(kKeepDepthSprite);
    EXPECT_FALSE(game.SpriteInfos[kKeepDepthSprite].IsValid());
    EXPECT_EQ(0u, game.SpriteInfos[kKeepDepthSprite].Flags);
    ExpectSameSpriteInfos(LoadedSpriteInfos(), game_def.SpriteInfos);
}

// Game::IsSpriteValid reads the live table: a sprite of the sprite file and a dynamic sprite are valid, a free slot, a
// sprite missing from the sprite file and a number outside the table are not. GameDef::IsSpriteValid (Def()) reads
// the definition's table, which has no sizes.
TEST_F(GameEntities, SpriteValidityIsTheLiveTables)
{
    Game &game = Game::Current();
    StartWithSpriteFile();
    EXPECT_TRUE(game.IsSpriteValid(kKeepDepthSprite));
    EXPECT_FALSE(game.Def().IsSpriteValid(kKeepDepthSprite));
    EXPECT_FALSE(game.IsSpriteValid(kMissingSprite));
    EXPECT_FALSE(game.IsSpriteValid(50)); // a slot of the table without a sprite
    EXPECT_FALSE(game.IsSpriteValid(-1));
    EXPECT_FALSE(game.IsSpriteValid(static_cast<int>(game.SpriteInfos.size())));

    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(8, 8, 32));
    ASSERT_GT(slot, 0);
    EXPECT_TRUE(game.IsSpriteValid(slot));
    free_dynamic_sprite(slot);
    EXPECT_FALSE(game.IsSpriteValid(slot));
}

// A dynamic sprite comes back from a save into the live sprite table of a game started again, with its flags; the
// definition's table stays as loaded
TEST_F(GameEntities, DynamicSpritesComeBackFromASaveIntoTheLiveTable)
{
    Game &game = Game::Current();
    StartWithSpriteFile();
    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(24, 12, 32));
    ASSERT_GT(slot, 0);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_DynamicSprites, saved, error)) << error;

    StartWithSpriteFile();
    ASSERT_FALSE(game.SpriteInfos[slot].IsValid());
    HSaveError err = Restore(saved, kSaveCmp_DynamicSprites);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(24, game.SpriteInfos[slot].Width);
    EXPECT_EQ(12, game.SpriteInfos[slot].Height);
    EXPECT_EQ(static_cast<uint32_t>(SPF_DYNAMICALLOC), game.SpriteInfos[slot].Flags);
    ExpectSameSpriteInfos(LoadedSpriteInfos(), game.Def().SpriteInfos);
    free_dynamic_sprite(slot);
}

// After unload_game and a second start the live sprite table is the definition's again, with the sprite file's sizes:
// nothing is left of the first game's dynamic sprite (its bitmap in Game::DynamicSprites included), deleted sprite,
// acquired surface and surface's flag
TEST_F(GameEntities, SecondStartTakesTheSpriteTableAgain)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    StartWithSpriteFile();
    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(24, 12, 32));
    ASSERT_GT(slot, 0);
    attach_dynsprite_surface(slot, 0);
    detach_dynsprite_surface(slot); // forgets the surface, keeps the flag
    ASSERT_NE(0u, game.SpriteInfos[slot].Flags & SPF_SURFACEACQUIRED);
    attach_dynsprite_surface(slot, 0); // a surface acquired again, which unload_game forgets
    ASSERT_EQ(1u, game.DynamicSprites.GetCount());
    EngineServices::Current().Sprites.DeleteSprite(kKeepDepthSprite);

    unload_game();
    EXPECT_TRUE(game.SpriteInfos.empty());
    EXPECT_TRUE(game_def.SpriteInfos.empty());
    EXPECT_EQ(0u, game.DynamicSprites.GetCount());
    EXPECT_TRUE(game.DynamicSpriteSurfaces.empty());

    StartWithSpriteFile();
    ExpectSpritesStartedWithTheFile();
    ExpectSameSpriteInfos(LoadedSpriteInfos(), game_def.SpriteInfos);
}

// A custom property of an element that nothing set has the definition's value, and the schema's default where the
// definition has none: element 1 of every kind has the definition's values, the others the defaults
TEST_F(GameEntities, PropertiesAreTheDefinitionsOrTheSchemasDefault)
{
    for (const PropertyKind &kind : PropertyKinds())
    {
        for (int i = 0; i < kind.Count; ++i)
            ExpectDefinitionsValues(kind, i);
    }
}

// A value set during play hides the definition's value and the schema's default, for a number and a text property;
// it is the element's own: the other elements of the kind keep theirs, and the definition's values stay as loaded. A
// property's name is not case-sensitive.
TEST_F(GameEntities, PropertySetDuringPlayIsTheElementsOwn)
{
    const GameDef &game_def = Game::Current().Def();
    GameDef made;
    MakeDefinition(made);
    for (const PropertyKind &kind : PropertyKinds())
    {
        SCOPED_TRACE(kind.Name);
        EXPECT_TRUE(kind.SetNumber(1, kNumberProperty, 12));
        EXPECT_TRUE(kind.SetText(1, kTextProperty, "blue"));
        EXPECT_EQ(12, kind.GetNumber(1, kNumberProperty));
        EXPECT_EQ("blue", kind.GetText(1, kTextProperty));
        ExpectDefaults(kind, 0);

        EXPECT_TRUE(kind.SetNumber(0, kNumberProperty, 3));
        EXPECT_EQ(3, kind.GetNumber(0, kNumberProperty));
        EXPECT_EQ(kTextDefault, kind.GetText(0, kTextProperty));
        EXPECT_EQ(12, kind.GetNumber(1, kNumberProperty));
        for (int i = 2; i < kind.Count; ++i)
            ExpectDefinitionsValues(kind, i);

        EXPECT_TRUE(kind.SetNumber(1, "WEIGHT", 13));
        EXPECT_EQ(13, kind.GetNumber(1, "weight"));
        EXPECT_EQ("blue", kind.GetText(1, "COLOR"));

        for (int i = 0; i < kind.Count; ++i)
            EXPECT_EQ(kind.Definition(made, i), kind.Definition(game_def, i)) << "element " << i;
    }
}

// The older functions that copy a character's or an inventory item's text property into a buffer make the same lookup
TEST_F(GameEntities, PropertyTextIntoABufferIsTheSameLookup)
{
    Game &game = Game::Current();
    char buffer[MAX_MAXSTRLEN];
    Character_GetPropertyText(&game.Characters[0], kTextProperty, buffer);
    EXPECT_STREQ(kTextDefault, buffer);
    Character_GetPropertyText(&game.Characters[1], kTextProperty, buffer);
    EXPECT_STREQ(kTextOfElement1, buffer);
    Character_SetTextProperty(&game.Characters[1], kTextProperty, "blue");
    Character_GetPropertyText(&game.Characters[1], kTextProperty, buffer);
    EXPECT_STREQ("blue", buffer);

    ScriptInvItem item0 = ItemObject(0);
    ScriptInvItem item1 = ItemObject(1);
    InventoryItem_GetPropertyText(&item0, kTextProperty, buffer);
    EXPECT_STREQ(kTextDefault, buffer);
    InventoryItem_GetPropertyText(&item1, kTextProperty, buffer);
    EXPECT_STREQ(kTextOfElement1, buffer);
    InventoryItem_SetTextProperty(&item1, kTextProperty, "blue");
    InventoryItem_GetPropertyText(&item1, kTextProperty, buffer);
    EXPECT_STREQ("blue", buffer);
}

// The values set during play come back from a save into the running game, for every kind that a save holds: the
// values set after the save are replaced by the saved ones
TEST_F(GameEntities, PropertiesSetDuringPlayComeBackFromASave)
{
    StartForRestore();
    const std::vector<PropertyKind> kinds = SavedPropertyKinds();
    for (const PropertyKind &kind : kinds)
    {
        kind.SetNumber(0, kNumberProperty, 20);
        kind.SetNumber(1, kNumberProperty, 21);
        kind.SetText(1, kTextProperty, "saved");
    }
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kPropertyComponents, saved, error)) << error;
    for (const PropertyKind &kind : kinds)
    {
        kind.SetNumber(0, kNumberProperty, 30);
        kind.SetNumber(1, kNumberProperty, 31);
        kind.SetText(1, kTextProperty, "changed");
    }

    HSaveError err = RestoreIntoTheRunningGame(saved, kPropertyComponents);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (const PropertyKind &kind : kinds)
    {
        SCOPED_TRACE(kind.Name);
        EXPECT_EQ(20, kind.GetNumber(0, kNumberProperty));
        EXPECT_EQ(kTextDefault, kind.GetText(0, kTextProperty));
        EXPECT_EQ(21, kind.GetNumber(1, kNumberProperty));
        EXPECT_EQ("saved", kind.GetText(1, kTextProperty));
        for (int i = 2; i < kind.Count; ++i)
            ExpectDefinitionsValues(kind, i);
    }
    ExpectDefinitionAsMade();
}

// A restore into the running game takes away a value set after the save where the save held none for that property:
// the element has the definition's value or the schema's default again (the save is read into a new game, which has
// none, then the games exchange their contents). For every kind; the audio clips' values, which no save holds, are
// taken away too.
TEST_F(GameEntities, RestoreTakesAwayPropertiesSetAfterTheSave)
{
    StartForRestore();
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kPropertyComponents, saved, error)) << error;
    const std::vector<PropertyKind> kinds = PropertyKinds();
    for (const PropertyKind &kind : kinds)
    {
        for (int i = 0; i < kind.Count; ++i)
        {
            kind.SetNumber(i, kNumberProperty, 40 + i);
            kind.SetText(i, kTextProperty, "after");
        }
    }

    HSaveError err = RestoreIntoTheRunningGame(saved, kPropertyComponents);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    for (const PropertyKind &kind : kinds)
    {
        for (int i = 0; i < kind.Count; ++i)
            ExpectDefinitionsValues(kind, i);
    }
}

// No save holds the audio clips' values set during play (on purpose, game_state.h says): they change no byte of the
// components that hold the other kinds' values, the audio and the game state. A restore takes them away, whichever
// components it restores (the new game has none): the clips have the definition's values or the schema's defaults again.
TEST_F(GameEntities, AudioClipPropertiesAreNotSavedAndARestoreClearsThem)
{
    StartForRestore();
    const SaveCmpSelection cmp =
        static_cast<SaveCmpSelection>(kPropertyComponents | kSaveCmp_Audio | kSaveCmp_GameState);
    std::vector<uint8_t> without, with;
    std::string error;
    ASSERT_TRUE(Save(cmp, without, error)) << error;
    for (int i = 0; i < kAudioClipCount; ++i)
    {
        AudioClip_SetProperty(&Game::Current().AudioClips[i], kNumberProperty, 50 + i);
        AudioClip_SetTextProperty(&Game::Current().AudioClips[i], kTextProperty, "saved");
    }
    ASSERT_TRUE(Save(cmp, with, error)) << error;
    EXPECT_TRUE(without == with);

    HSaveError err = RestoreIntoTheRunningGame(with, kSaveCmp_Characters);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    const std::vector<PropertyKind> kinds = PropertyKinds();
    const auto clips =
        std::find_if(kinds.begin(), kinds.end(), [](const PropertyKind &kind) { return kind.Name == "audio clip"; });
    ASSERT_NE(kinds.end(), clips);
    for (int i = 0; i < kAudioClipCount; ++i)
        ExpectDefinitionsValues(*clips, i);
}

// A game that has a value set during play on two elements of every kind that a save holds, saved, restored into the
// running game and saved again gives the same bytes
TEST_F(GameEntities, PropertiesSavedRestoredAndSavedAgainGiveTheSameBytes)
{
    StartForRestore();
    // one value per element: a map of several values is written in the hash map's iteration order
    // (Properties::WriteValues), which a restored map need not have again, so only the set of entries is the same
    for (const PropertyKind &kind : SavedPropertyKinds())
    {
        kind.SetNumber(0, kNumberProperty, 60);
        kind.SetText(1, kTextProperty, "saved");
    }
    std::vector<uint8_t> first, second;
    std::string error;
    ASSERT_TRUE(Save(kPropertyComponents, first, error)) << error;
    HSaveError err = RestoreIntoTheRunningGame(first, kPropertyComponents);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ASSERT_TRUE(Save(kPropertyComponents, second, error)) << error;
    EXPECT_EQ(first.size(), second.size());
    EXPECT_TRUE(first == second);
}

// In its save block, the values set during play on an element are one property map in place of the empty map that the
// element has without them; nothing else in the block changes. For every kind that a save holds: a map of a record
// (PropertyOverrides).
TEST_F(GameEntities, PropertiesSetDuringPlayAreAPropertyMapInTheirComponent)
{
    StringIMap values;
    values[kNumberProperty] = "21";
    values[kTextProperty] = "saved";
    // the kinds one after the other: a kind's save with and without its values also holds the values of the kinds
    // before it, the same in both
    for (const PropertyKind &kind : SavedPropertyKinds())
    {
        SCOPED_TRACE(kind.Name);
        std::vector<uint8_t> without, with;
        std::string error;
        ASSERT_TRUE(Save(kind.Component, without, error)) << error;
        kind.SetNumber(1, kNumberProperty, 21);
        kind.SetText(1, kTextProperty, "saved");
        ASSERT_TRUE(Save(kind.Component, with, error)) << error;

        const std::vector<uint8_t> empty_map = PropertyRecordBytes(StringIMap());
        const std::vector<uint8_t> map = PropertyRecordBytes(values);
        const std::vector<uint8_t> data_without = BlockData(without, kind.ComponentName);
        const std::vector<uint8_t> data_with = BlockData(with, kind.ComponentName);
        ASSERT_FALSE(data_without.empty());
        ASSERT_EQ(data_without.size() + map.size() - empty_map.size(), data_with.size());
        const auto differ = std::mismatch(data_without.begin(), data_without.end(), data_with.begin());
        ASSERT_NE(data_without.end(), differ.first);
        // the maps differ first in their count, with which a record's map starts
        const size_t at = static_cast<size_t>(differ.first - data_without.begin());
        std::vector<uint8_t> expected(data_without.begin(), data_without.begin() + at);
        EXPECT_TRUE(std::equal(empty_map.begin(), empty_map.end(), data_without.begin() + at));
        expected.insert(expected.end(), map.begin(), map.end());
        expected.insert(expected.end(), data_without.begin() + at + empty_map.size(), data_without.end());
        EXPECT_TRUE(expected == data_with);
    }
}

// unload_game keeps nothing of the values set during play: after it, the game started again from its definition has
// the definition's values and the schema's defaults, for every kind
TEST_F(GameEntities, UnloadedGameKeepsNoPropertyValues)
{
    for (const PropertyKind &kind : PropertyKinds())
    {
        for (int i = 0; i < kind.Count; ++i)
        {
            kind.SetNumber(i, kNumberProperty, 70 + i);
            kind.SetText(i, kTextProperty, "first game");
        }
    }

    unload_game();
    MakeDefinition(Definition());
    StartGame();
    for (const PropertyKind &kind : PropertyKinds())
    {
        for (int i = 0; i < kind.Count; ++i)
            ExpectDefinitionsValues(kind, i);
    }
}

// The characters, inventory items, dialogs, audio clips, GUIs and controls hold their values set during play
// (PropertyOverrides): the live copies that StartFromDefinitions makes from the definitions have none, whatever the
// elements they replace had (RestartGame, which starts the game without unload_game)
TEST_F(GameEntities, LiveCopiesStartWithoutPropertyValues)
{
    Game &game = Game::Current();
    const std::vector<PropertyKind> kinds = PropertyKinds();
    ASSERT_EQ(4u + 1u + std::size(kControlTypes), kinds.size());
    for (const PropertyKind &kind : kinds)
    {
        for (int i = 0; i < kind.Count; ++i)
            kind.SetNumber(i, kNumberProperty, 80 + i);
    }

    RestartGame();
    for (const Character &ch : game.Characters)
        EXPECT_TRUE(ch.PropertyOverrides.empty());
    for (const InventoryItem &item : game.InventoryItems)
        EXPECT_TRUE(item.PropertyOverrides.empty());
    for (const Dialog &dialog : game.Dialogs)
        EXPECT_TRUE(dialog.PropertyOverrides.empty());
    for (const AudioClip &clip : game.AudioClips)
        EXPECT_TRUE(clip.PropertyOverrides.empty());
    for (const GUIMain &gui : game.Guis)
        EXPECT_TRUE(gui.GetPropertyOverrides().empty());
    for (GUIControlType type : kControlTypes)
    {
        for (int i = 0; i < kGuiCount; ++i)
            EXPECT_TRUE(ControlOf(game, type, i)->GetPropertyOverrides().empty()) << type << " " << i;
    }
    for (const PropertyKind &kind : kinds)
    {
        for (int i = 0; i < kind.Count; ++i)
            ExpectDefinitionsValues(kind, i);
    }
}

// The script's game.no_multiloop_repeat, game.disable_antialiasing and game.disable_dialog_parser read back what the
// script wrote: 0, 1 and any other number (an int behind each today; the engine tests each for 0 only, so a number
// other than 0 acts as 1)
TEST_F(GameEntities, ScriptFlagsReadBackWhatTheScriptWrote)
{
    Game &game = Game::Current();
    for (const int offset : {kNoMultiLoopRepeatOffset, kDisableAntialiasingOffset, kDisableDialogParserOffset})
    {
        for (const int value : {0, 1, 5, -1, 0})
        {
            GameStaticManager.WriteInt32(&game.Play, offset, value);
            EXPECT_EQ(value, GameStaticManager.ReadInt32(&game.Play, offset)) << "offset " << offset;
        }
    }
}

// game.disable_antialiasing: 0 lets the sprites be antialiased where the player's setup asks for it, any other number
// does not (GameState::ShouldAASprites, which the drawing code asks)
TEST_F(GameEntities, DisableAntialiasingTurnsSpriteAntialiasingOff)
{
    Game &game = Game::Current();
    EngineServices &services = EngineServices::Current();
    for (const bool setup : {true, false})
    {
        services.Config.AntialiasSprites = setup;
        for (const int value : {0, 1, 5, -1})
        {
            GameStaticManager.WriteInt32(&game.Play, kDisableAntialiasingOffset, value);
            EXPECT_EQ(setup && value == 0, game.Play.ShouldAASprites()) << "setup " << setup << ", value " << value;
        }
    }
}

// game.disable_dialog_parser: a number other than 0 hides the parser of a dialog that shows one, so that a dialog with
// a single option on chooses it at once without showing the options. (With 0 the options and the parser would be
// shown, a blocking loop: not reached here.) A dialog without a parser chooses its single option at once whatever the
// value.
TEST_F(GameEntities, DisableDialogParserLetsASingleOptionBeChosenAtOnce)
{
    Game &game = Game::Current();
    ScriptDialog dialog0 = DialogObject(0);
    ScriptDialog dialog1 = DialogObject(1);
    // the dialogs' third options off: the first is the only one on
    Dialog_SetOptionState(&dialog0, 3, 0);
    Dialog_SetOptionState(&dialog1, 3, 0);
    game.Dialogs[0].Flags |= DTFLG_SHOWPARSER; // as the game file gives it
    ASSERT_EQ(0, game.Play.ShowSingleDialogOption);
    for (const int value : {1, 5, -1})
    {
        GameStaticManager.WriteInt32(&game.Play, kDisableDialogParserOffset, value);
        EXPECT_EQ(value == 0, game.Play.IsDialogParserEnabled()) << "value " << value;
        EXPECT_EQ(0, show_dialog_options(0, false)) << "value " << value;
    }
    for (const int value : {0, 1})
    {
        GameStaticManager.WriteInt32(&game.Play, kDisableDialogParserOffset, value);
        EXPECT_EQ(0, show_dialog_options(1, false)) << "value " << value;
    }
}

// game.no_multiloop_repeat: with 0 a repeated animation of a loop that the loop before runs into starts again from the
// first loop of the sequence; any other number starts it again from its own loop (CycleViewAnim, which animates the
// characters, objects, overlays and buttons)
TEST_F(GameEntities, NoMultiLoopRepeatKeepsTheRepeatInItsLoop)
{
    Game &game = Game::Current();
    ASSERT_TRUE(game.Views[kFramedView].Loops[0].RunNextLoop());
    for (const int value : {0, 1, 5, -1})
    {
        SCOPED_TRACE(testing::Message() << "value " << value);
        GameStaticManager.WriteInt32(&game.Play, kNoMultiLoopRepeatOffset, value);
        EXPECT_EQ(value == 0, game.Play.ShouldRepeatMultiLoop());
        uint16_t loop = 1;
        uint16_t frame = kFrameCount - 1;
        AnimFlowParams anim(kAnimFlow_Repeat, kAnimDirForward);
        EXPECT_TRUE(CycleViewAnim(game, kFramedView, loop, frame, anim));
        EXPECT_EQ(value == 0 ? 0 : 1, loop);
        EXPECT_EQ(0, frame);
    }
}

// The kinds of input that may skip the current wait are the running game's (GameState::GetWaitSkipType), which
// Game.BlockingWaitSkipType gives as the script's InputType flags
TEST_F(GameEntities, WaitSkipTypeIsTheRunningGames)
{
    Game &game = Game::Current();
    game.Play.WaitSkipType = SKIP_KEYPRESS | SKIP_MOUSECLICK;
    EXPECT_EQ(SKIP_KEYPRESS | SKIP_MOUSECLICK, game.Play.GetWaitSkipType());
    EXPECT_EQ((SKIP_KEYPRESS | SKIP_MOUSECLICK) << SKIP_RESULT_TYPE_SHIFT, Game_BlockingWaitSkipType());
    game.Play.WaitSkipType = SKIP_NONE;
    EXPECT_EQ(SKIP_NONE, game.Play.GetWaitSkipType());
}

// Voice speech is played when the voice files are there and the game is not skipping a cutscene, and, for a blocking
// speech, the speech mode is not text only (GameState::ShouldPlayVoiceSpeech, ShouldPlayVoiceSpeechNonBlocking)
TEST_F(GameEntities, VoiceSpeechPlaysWithTheVoiceFilesAndNoSkipping)
{
    Game &game = Game::Current();
    EngineServices &services = EngineServices::Current();
    struct Case
    {
        bool VoiceAvail;
        int FastForward;
        SpeechMode Mode;
        bool Blocking;
        bool NonBlocking;
    };
    for (const Case &c : {Case{true, 0, kSpeech_VoiceText, true, true}, Case{true, 0, kSpeech_VoiceOnly, true, true},
                          Case{true, 0, kSpeech_TextOnly, false, true}, Case{true, 1, kSpeech_VoiceText, false, false},
                          Case{false, 0, kSpeech_VoiceText, false, false}})
    {
        SCOPED_TRACE(testing::Message() << "voice " << c.VoiceAvail << ", fast forward " << c.FastForward << ", mode "
                                        << c.Mode);
        services.VoiceAvail = c.VoiceAvail;
        game.Play.FastForward = c.FastForward;
        game.Play.SpeechVoiceMode = c.Mode;
        EXPECT_EQ(c.Blocking, game.Play.ShouldPlayVoiceSpeech());
        EXPECT_EQ(c.NonBlocking, game.Play.ShouldPlayVoiceSpeechNonBlocking());
    }
}

// A game started aside (StartGame, with the game made current for the time of it) leaves the current game as it was:
// its fields by their tables, its values, its room, its managed objects (each handle of its Handles still resolves to
// its own address), its dynamic sprite; nothing is added to the script system's symbols. Made current, the game aside
// has a room and a pool of its own, the room context's starting values, and its handles resolve to its own addresses.
TEST_F(GameEntities, GameStartedAsideLeavesTheCurrentGameAsItWas)
{
    Game &first = Game::Current();
    StartWithSpriteFile();
    pool.Reset();
    StartWholeGame(first);
    // the first game during play
    AlterFields(first.Play, FieldRole::Saved);
    for (Character &ch : first.Characters)
        AlterParts<CharacterDef, CharacterState>(ch, FieldRole::Saved);
    SetGuiValues(1, 200);
    first.Palette[3].r = 33;
    first.GetRoom().BgFrame = 2;
    first.GetRoom().WalkableAreasOn[4] = 0;
    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(8, 8, 32));
    ASSERT_GT(slot, 0);
    Bitmap *first_sprite = first.DynamicSprites.Get(slot);
    const std::string first_room = RoomStartLines(first.GetRoom());
    const std::string first_values = GameValueLines(first);
    const std::string first_state = StateLines(first.Play);
    std::string first_characters;
    for (const Character &ch : first.Characters)
        first_characters += FieldLines<CharacterDef>(ch) + FieldLines<CharacterState>(ch);
    const size_t symbols = SymbolCount();

    Game second(Definition());
    StartWholeGame(second);
    EXPECT_EQ(&first, &Game::Current());
    EXPECT_EQ(&first.GetRoom(), &Room::Current());
    EXPECT_EQ(symbols, SymbolCount());
    EXPECT_EQ(first_state, StateLines(first.Play));
    EXPECT_EQ(first_values, GameValueLines(first));
    std::string characters;
    for (const Character &ch : first.Characters)
        characters += FieldLines<CharacterDef>(ch) + FieldLines<CharacterState>(ch);
    EXPECT_EQ(first_characters, characters);
    EXPECT_EQ(first_room, RoomStartLines(first.GetRoom()));
    ExpectHandlesResolveInGame(first);
    EXPECT_EQ(first_sprite, EngineServices::Current().Sprites[slot]);
    EXPECT_EQ(8, first.SpriteInfos[slot].Width);
    EXPECT_EQ(&first.SpriteInfos, EngineServices::Current().Sprites.GetSpriteInfos());

    {
        CurrentGameScope scope(second);
        EXPECT_EQ(&second, &Game::Current());
        EXPECT_EQ(&second.GetRoom(), &Room::Current());
        EXPECT_NE(&first.GetRoom(), &second.GetRoom());
        EXPECT_EQ(&second.SpriteInfos, EngineServices::Current().Sprites.GetSpriteInfos());
        ExpectHandlesResolveInGame(second);
        // the first game's dynamic sprite is not the second's
        EXPECT_FALSE(EngineServices::Current().Sprites.DoesSpriteExist(slot));
    }
    // a new Room's values, with every walkable area on: what the engine's room has before the first room is loaded
    Game new_game(Definition());
    std::string started_room = RoomStartLines(new_game.GetRoom());
    const std::string walkable_label = "WalkableAreasOn: ";
    started_room.replace(started_room.find(walkable_label) + walkable_label.size(), MAX_WALK_AREAS,
                         std::string(MAX_WALK_AREAS, '1'));
    EXPECT_EQ(started_room, RoomStartLines(second.GetRoom()));
    EndGame(second);
    EXPECT_EQ(&first, &Game::Current());
    free_dynamic_sprite(slot);
}

// Two games started from one definition, one of them aside, are equal field by field; each game's pool holds its own
// objects at its own addresses, by the same handles
TEST_F(GameEntities, GamesStartedFromOneDefinitionAreEqual)
{
    Game &first = Game::Current();
    pool.Reset();
    StartWholeGame(first);
    Game second(Definition());
    StartWholeGame(second);

    EXPECT_EQ("", DiffGames(first, second));
    EXPECT_EQ(RoomStartLines(first.GetRoom()), RoomStartLines(second.GetRoom()));
    EXPECT_EQ(first.Handles.Characters, second.Handles.Characters);
    EXPECT_EQ(first.Handles.GuiControls, second.Handles.GuiControls);
    EXPECT_EQ(first.Handles.Regions, second.Handles.Regions);
    ExpectHandlesResolveInGame(first);
    {
        CurrentGameScope scope(second);
        ExpectHandlesResolveInGame(second);
    }
    EndGame(second);
}

// A save's components written from a game during play and read into a game started aside give a game equal to the
// first by the fields that a save holds and the definition gives (DiffGames without the derived fields; PLAN.md 5.11:
// "a test builds two Game objects, runs one, restores a save into the other and compares"); the first game is not
// touched by the read
TEST_F(GameEntities, SaveReadIntoAGameAsideGivesTheGameThatWroteIt)
{
    Game &first = Game::Current();
    pool.Reset();
    StartWholeGame(first);
    // the first game during play: the saved fields of the game state (the lists sized by the game, which AlterFields
    // lengthens, are changed by element), of the characters (but the script name, the game's:
    // EveryCharacterFieldIsRestored), items, dialogs, cursors, views, audio types and GUIs
    const std::vector<int> audio_type_volumes = first.Play.DefaultAudioTypeVolumes;
    AlterFields(first.Play, FieldRole::Saved);
    first.Play.DefaultAudioTypeVolumes = audio_type_volumes;
    first.Play.DefaultAudioTypeVolumes[1] = 55;
    first.Guis[1].GetPropertyOverrides()[kNumberProperty] = "77";
    first.GuiSliders[0].GetPropertyOverrides()[kTextProperty] = "blue";
    for (Character &ch : first.Characters)
    {
        const String script_name = ch.ScriptName;
        AlterParts<CharacterDef, CharacterState>(ch, FieldRole::Saved);
        ch.ScriptName = script_name;
    }
    for (InventoryItem &item : first.InventoryItems)
        AlterParts<InventoryItemDef, InventoryItemState>(item, FieldRole::Saved);
    for (Dialog &dialog : first.Dialogs)
    {
        AlterParts<DialogDef, DialogState>(dialog, FieldRole::Saved);
        for (DialogOption &option : dialog.Options)
            option.Flags |= DFLG_TEXTSET; // a changed text is saved with its flag (EveryDialogOptionFieldIsRestored)
    }
    for (MouseCursor &cursor : first.MouseCursors)
        AlterFields(cursor, FieldRole::Saved);
    AlterFields(first.Views[kFramedView], FieldRole::Saved);
    for (AudioClipType &type : first.AudioClipTypes)
        AlterFields(type, FieldRole::Saved);
    SetGuiValues(0, 200);
    SetGuiValues(1, 300);
    const SaveCmpSelection cmp =
        static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_Audio | kSaveCmp_Characters | kSaveCmp_Dialogs |
                                      kSaveCmp_GUI | kSaveCmp_InvItems | kSaveCmp_Cursors | kSaveCmp_Views);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(cmp, saved, error)) << error;
    const std::string first_state = StateLines(first.Play);
    const std::string first_values = GameValueLines(first);

    Game second(Definition());
    StartWholeGame(second);
    ASSERT_NE("", DiffGames(first, second, false));
    {
        CurrentGameScope scope(second);
        HSaveError err = Restore(saved, cmp);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    }
    EXPECT_EQ("", DiffGames(first, second, false));
    EXPECT_EQ(first_state, StateLines(first.Play));
    EXPECT_EQ(first_values, GameValueLines(first));
    // the GUIs and their controls by their records (the custom properties' play values among them), the redraw flags
    // that the reader sets cleared
    ClearGuiRedrawFlags(first);
    ClearGuiRedrawFlags(second);
    std::vector<std::string> gui_lines;
    AddGuiLines(gui_lines, second, first);
    EXPECT_TRUE(gui_lines.empty()) << gui_lines.front();
    ExpectHandlesResolveInGame(first);
    EndGame(second);
}

// A game aside that owns dynamic sprites in the slots of the current game's (one an overlay's, one a script object's)
// is ended and destroyed without freeing or replacing the current game's sprites; it has none of its own left
TEST_F(GameEntities, EndedGameAsideFreesNoSpriteOfTheCurrentGame)
{
    EngineServices &services = EngineServices::Current();
    Game &first = Game::Current();
    StartWithSpriteFile();
    const int slot_a = add_dynamic_sprite(std::make_unique<Bitmap>(8, 8, 32));
    const int slot_b = add_dynamic_sprite(std::make_unique<Bitmap>(9, 9, 32));
    ASSERT_GT(slot_a, 0);
    ASSERT_GT(slot_b, 0);
    Bitmap *sprite_a = first.DynamicSprites.Get(slot_a);
    Bitmap *sprite_b = first.DynamicSprites.Get(slot_b);

    auto second = std::make_unique<Game>(Definition());
    StartWholeGame(*second);
    {
        CurrentGameScope scope(*second);
        const int over_id =
            static_cast<int>(add_screen_overlay(false, 0, 0, OVER_CUSTOM, std::make_unique<Bitmap>(4, 4, 32)));
        ASSERT_NE(nullptr, get_overlay(over_id));
        EXPECT_EQ(slot_a, get_overlay(over_id)->GetSpriteNum());
        const int sprite_slot = add_dynamic_sprite(std::make_unique<Bitmap>(5, 5, 32));
        EXPECT_EQ(slot_b, sprite_slot);
        new ScriptDynamicSprite(sprite_slot); // registered with the second game's pool, which owns it
        EXPECT_EQ(2u, second->DynamicSprites.GetCount());
    }
    EndGame(*second);
    EXPECT_EQ(&first, &Game::Current());
    EXPECT_EQ(0u, second->DynamicSprites.GetCount());
    EXPECT_EQ(0u, second->Overlays.ByID.GetCount());
    second.reset();

    EXPECT_EQ(sprite_a, services.Sprites[slot_a]);
    EXPECT_EQ(sprite_b, services.Sprites[slot_b]);
    EXPECT_EQ(8, first.SpriteInfos[slot_a].Width);
    EXPECT_EQ(9, first.SpriteInfos[slot_b].Width);
    EXPECT_TRUE(first.SpriteInfos[slot_a].IsDynamicSprite());
    EXPECT_EQ(2u, first.DynamicSprites.GetCount());
    free_dynamic_sprite(slot_a);
    free_dynamic_sprite(slot_b);
}

// A game aside sends the draw module nothing (Game::IsCurrentAside): a dynamic sprite that it adds and frees in a slot
// that the running game also uses does not run the running game's callbacks for that sprite; a change of the running
// game's own sprite does
TEST_F(GameEntities, GameAsideNotifiesNoSpriteChange)
{
    StartWithSpriteFile();
    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(8, 8, 32));
    ASSERT_GT(slot, 0);
    struct Listener final : ISpriteUser
    {
        int Count = 0;
        void OnSpriteUpdate(int) override { Count++; }
    } listener;
    add_sprite_changed_callback(slot, &listener);
    EXPECT_FALSE(Game::IsCurrentAside());

    auto second = std::make_unique<Game>(Definition());
    StartWholeGame(*second);
    {
        CurrentGameScope scope(*second);
        EXPECT_TRUE(Game::IsCurrentAside());
        const int second_slot = add_dynamic_sprite(std::make_unique<Bitmap>(5, 5, 32));
        EXPECT_EQ(slot, second_slot);
        free_dynamic_sprite(second_slot);
    }
    EXPECT_FALSE(Game::IsCurrentAside());
    EXPECT_EQ(0, listener.Count);
    game_sprite_updated(slot);
    EXPECT_EQ(1, listener.Count);

    EndGame(*second);
    remove_sprite_changed_callback(slot, &listener);
    free_dynamic_sprite(slot);
}

namespace
{

// Everything a game holds that ExchangeContents exchanges, one line each, its script data image apart: its fields by
// their tables (FieldLines, the derived ones included), its values that have no table (GameValueLines, with the GUIs'
// and their controls'), the values of the state structs, the lists of handles, its room (by address, and the values
// RoomStartLines prints), its room states (by address), its overlays and their animations, move lists, button
// animations, script shaders' numbers, videos (by id), its dynamic sprites (by bitmap address), the drawing surfaces'
// handles, its sprite table but the sprite file's sprites (the cache's own, IsAssetSprite), its viewports.
// A member of Game that ExchangeContents exchanges has a line here and a change in ChangeEveryGroup (PLAN.md 5.14).
std::string ContentLines(Game &game)
{
    std::ostringstream text;
    text << FieldLines(game.Play, "Play ");
    for (size_t i = 0; i < game.Characters.size(); ++i)
    {
        const std::string prefix = "character " + std::to_string(i) + " ";
        text << FieldLines<CharacterDef>(game.Characters[i], prefix)
             << FieldLines<CharacterState>(game.Characters[i], prefix);
    }
    for (size_t i = 0; i < game.InventoryItems.size(); ++i)
    {
        const std::string prefix = "item " + std::to_string(i) + " ";
        text << FieldLines<InventoryItemDef>(game.InventoryItems[i], prefix)
             << FieldLines<InventoryItemState>(game.InventoryItems[i], prefix);
    }
    for (size_t i = 0; i < game.Dialogs.size(); ++i)
    {
        const std::string prefix = "dialog " + std::to_string(i) + " ";
        text << FieldLines<DialogDef>(game.Dialogs[i], prefix) << FieldLines<DialogState>(game.Dialogs[i], prefix);
    }
    for (size_t i = 0; i < game.MouseCursors.size(); ++i)
        text << FieldLines<MouseCursorDef>(game.MouseCursors[i], "cursor " + std::to_string(i) + " ");
    for (size_t i = 0; i < game.Views.size(); ++i)
        text << FieldLines<ViewDef>(game.Views[i], "view " + std::to_string(i) + " ");
    for (size_t i = 0; i < game.AudioClipTypes.size(); ++i)
        text << FieldLines<AudioClipTypeDef>(game.AudioClipTypes[i], "audio type " + std::to_string(i) + " ");
    for (size_t i = 0; i < game.AudioClips.size(); ++i)
    {
        const std::string prefix = "audio clip " + std::to_string(i) + " ";
        text << FieldLines<AudioClipDef>(game.AudioClips[i], prefix)
             << FieldLines<AudioClipState>(game.AudioClips[i], prefix);
    }
    text << GameValueLines(game);
    text << "PlayerChar: " << (game.PlayerChar ? game.PlayerChar - game.Characters.data() : -1) << "\n";
    text << "ScPlayerCharPtr: " << game.ScPlayerCharPtr << "\n";
    text << "CharLowestYp: " << game.CharLowestYp << "\nObjLowestYp: " << game.ObjLowestYp << "\n";
    text << "FramesPerSecond: " << game.FramesPerSecond << "\nMouseOnIface: " << game.MouseOnIface << "\n";
    text << "RoomChange: " << game.RoomChange.Pos << "," << game.RoomChange.X << "\n";
    text << "Speech: " << game.Speech.CharSpeaking << ","
         << (game.Speech.FaceTalkChar ? game.Speech.FaceTalkChar - game.Characters.data() : -1) << "\n";
    text << "TextLayout: " << game.TextLayout.LongestLine << "\n";
    text << "Cursor: " << game.Cursor.Mode << "," << game.Cursor.Look << "\n";
    text << "BuiltinDialogs: " << game.BuiltinDialogs.Font << "\n";
    text << "Events: " << game.Events.Queue.size() << "," << game.Events.InLeavesScreen << "\n";
    text << "LipSync: " << game.LipSync.CurLine << "," << game.LipSync.LoopsPerCharacter << ","
         << game.LipSync.CurLinePhoneme << "\n";
    text << "MainColTable: " << static_cast<int>(game.MainColTable.data[1][2]) << "\n";
    auto list = [&text](const char *name, const std::vector<int> &handles)
    {
        text << name << ":";
        for (int handle : handles)
            text << " " << handle;
        text << "\n";
    };
    list("Handles.Characters", game.Handles.Characters);
    list("Handles.Objects", game.Handles.Objects);
    list("Handles.Guis", game.Handles.Guis);
    list("Handles.Hotspots", game.Handles.Hotspots);
    list("Handles.Regions", game.Handles.Regions);
    list("Handles.WalkableAreas", game.Handles.WalkableAreas);
    list("Handles.WalkBehinds", game.Handles.WalkBehinds);
    list("Handles.InvItems", game.Handles.InvItems);
    list("Handles.Dialogs", game.Handles.Dialogs);
    for (const std::vector<int> &controls : game.Handles.GuiControls)
        list("Handles.GuiControls", controls);
    list("Handles.AudioClips", game.Handles.AudioClips);
    list("Handles.Joysticks", game.Handles.Joysticks);
    list("Handles.TouchPointers", game.Handles.TouchPointers);
    text << "Room: " << &game.GetRoom() << "\n" << RoomStartLines(game.GetRoom());
    for (int i = 0; i < MAX_ROOMS; ++i)
    {
        if (game.RoomStates[i])
            text << "RoomStates[" << i << "]: " << game.RoomStates[i].get() << "\n";
    }
    for (int32_t id = 0; id < static_cast<int32_t>(game.Overlays.ByID.size()); ++id)
    {
        if (game.Overlays.ByID.IsInUse(id))
        {
            const ScreenOverlay &over = game.Overlays.ByID[id];
            text << "overlay " << id << ": sprite " << over.GetSpriteNum() << " at " << over.GetX() << "\n";
        }
    }
    for (const AnimatedOverlay &animation : game.Overlays.Animations)
        text << "overlay animation: of overlay " << animation.GetOverID() << "\n";
    text << "AnimationOfOverlay:";
    for (size_t animation : game.Overlays.AnimationOfOverlay)
        text << " " << (animation == SIZE_MAX ? -1 : static_cast<int>(animation));
    text << "\nFreeAnimationIDs: " << game.Overlays.FreeAnimationIDs.size();
    if (!game.Overlays.FreeAnimationIDs.empty())
        text << ", first " << game.Overlays.FreeAnimationIDs.front();
    text << "\nMoveLists: " << game.MoveLists.Lists.size() << "\n";
    text << "ButtonAnimations: " << game.ButtonAnimations.size() << "\n";
    text << "ShaderRegistry: " << game.ShaderRegistry.NextShaderIndex << "\n";
    std::vector<int> videos;
    for (const auto &video : game.Videos.Controls)
        videos.push_back(video.first);
    std::sort(videos.begin(), videos.end());
    text << "Videos:";
    for (int id : videos)
        text << " " << id;
    text << "\n";
    std::vector<std::pair<sprkey_t, Bitmap *>> sprites;
    game.DynamicSprites.ForEachSlot([&sprites](sprkey_t slot, Bitmap *bitmap) { sprites.emplace_back(slot, bitmap); });
    std::sort(sprites.begin(), sprites.end());
    for (const auto &sprite : sprites)
        text << "dynamic sprite " << sprite.first << ": " << sprite.second << "\n";
    for (const auto &surface : game.DynamicSpriteSurfaces)
        text << "surface of " << surface.first << ": " << surface.second << "\n";
    text << "DynamicSurfaces[0]: " << game.DynamicSurfaces[0].get() << "\n";
    const SpriteCache &cache = EngineServices::Current().Sprites;
    for (size_t i = 0; i < game.SpriteInfos.size(); ++i)
    {
        // the sprite file's sprites' infos are the cache's, which writes them into the table attached to it
        if (cache.IsAssetSprite(static_cast<sprkey_t>(i)))
            continue;
        const SpriteInfo &info = game.SpriteInfos[i];
        text << "sprite info " << i << ": " << info.Width << "x" << info.Height << "x" << info.ColorDepth << " "
             << info.Flags << "\n";
    }
    const Rect ui = game.Viewports.GetUIViewport();
    text << "UI viewport: " << ui.GetWidth() << "x" << ui.GetHeight() << "\n";
    text << "room viewports: " << game.Viewports.GetRoomViewportCount() << "\n";
    return text.str();
}

// Changes every member that ExchangeContents exchanges in the game, which must be the current one, by n (1 and 2
// give two different games): the fields of the tables (AlterFields n times), the GUIs and their controls, the values
// without a table, the state structs, the handles of the joysticks and the touch pointers, the room and a room state,
// n overlays with their own dynamic sprites and an animation each (the last one's removed again, which leaves a free
// record), n dynamic sprites, the first with a drawing surface's handle (the pixels of the color n), the move lists,
// the button animations, the shaders' numbers, the viewports. Two games so changed hold their dynamic sprites in
// different slots. Not changed here: the videos (a test gives the game a slot without a control, which a game that is
// ended may not have: making a control opens the video core).
void ChangeEveryGroup(Game &game, int n)
{
    ASSERT_EQ(&game, &Game::Current());
    for (int times = 0; times < n; ++times)
    {
        AlterFields(game.Play, FieldRole::Saved);
        for (Character &ch : game.Characters)
        {
            AlterFields<CharacterDef>(ch, FieldRole::Saved);
            AlterFields<CharacterState>(ch, FieldRole::Saved);
        }
        for (InventoryItem &item : game.InventoryItems)
            AlterFields<InventoryItemState>(item, FieldRole::Saved);
        for (Dialog &dialog : game.Dialogs)
            AlterFields<DialogDef>(dialog, FieldRole::Saved);
        for (MouseCursor &cursor : game.MouseCursors)
            AlterFields(cursor, FieldRole::Saved);
        AlterFields(game.Views[kFramedView], FieldRole::Saved);
        for (AudioClipType &type : game.AudioClipTypes)
            AlterFields(type, FieldRole::Saved);
        // a clip's play state is its property overrides, which the clips' block saves by itself (a transient row)
        for (AudioClip &clip : game.AudioClips)
            AlterFields<AudioClipState>(clip, FieldRole::Transient);
    }
    for (int g = 0; g < static_cast<int>(game.Guis.size()); ++g)
        SetGuiValues(g, 100 * n);
    game.Options[OPT_DIALOGGAP] = 10 * n;
    game.Palette[5].g = static_cast<unsigned char>(n);
    game.MainColTable.data[1][2] = static_cast<unsigned char>(n);
    setup_player_character(n == 1 ? 0 : 2);
    game.DialogBulletSprite = n;
    game.InventoryCursorHotspotSprite = n;
    game.InventoryCursorHotspotColor = n;
    game.InventoryCursorHotspotCrossColor = n;
    game.DefaultLipSyncFrame = n;
    game.CharLowestYp = n;
    game.ObjLowestYp = n;
    game.FramesPerSecond = 30 + n;
    game.Paused = n;
    game.IfacePopped = n;
    game.MouseOnIface = n;
    game.RoomChange.Pos = n;
    game.Speech.CharSpeaking = n;
    game.Speech.FaceTalkChar = &game.Characters[n];
    game.TextLayout.LongestLine = n;
    game.Cursor.Mode = n;
    game.BuiltinDialogs.Font = n;
    game.Events.InLeavesScreen = n;
    game.Events.Queue.resize(static_cast<size_t>(n));
    game.LipSync.CurLine = n;
    game.LipSync.LoopsPerCharacter = n;
    game.LipSync.CurLinePhoneme = n;
    game.Handles.Joysticks.push_back(100 * n);
    game.Handles.TouchPointers.push_back(200 * n);
    game.DynamicSurfaces[0] = std::make_unique<Bitmap>(n, n, 32);
    game.GetRoom().BgFrame = n;
    game.GetRoom().WalkableAreasOn[n] = 0;
    game.RoomStates[n] = std::make_unique<RoomState>();
    for (int i = 0; i < n; ++i)
    {
        add_movelist(MoveList());
        game.ButtonAnimations.emplace_back();
    }
    game.ShaderRegistry.NextShaderIndex += static_cast<uint32_t>(n);
    game.Viewports.SetUIViewport(RectWH(0, 0, 100 + n, 100));
    for (int i = 0; i < n; ++i)
    {
        auto pixels = std::make_unique<Bitmap>(8 + n, 8 + n, 32);
        pixels->Clear(0xFF000000 | static_cast<color_t>(n));
        const int slot = add_dynamic_sprite(std::move(pixels));
        ASSERT_GT(slot, 0);
        if (i == 0)
            game.DynamicSpriteSurfaces.insert(std::make_pair(slot, 1000 * n));
        const int over_id =
            static_cast<int>(add_screen_overlay(false, n, n, OVER_CUSTOM, std::make_unique<Bitmap>(4, 4, 32)));
        AddAnimatedOverlay(AnimatedOverlay(over_id, 0u));
        if (i == n - 1)
            RemoveAnimatedOverlay(over_id);
    }
    // last: nothing above may take the game for one that has a room on screen
    game.DisplayedRoom = n;
}

} // namespace

// ExchangeContents gives each of two games started from one definition what the other held, in every member that it
// exchanges, and a second exchange gives each its own again. The current game's pool then holds the objects that came
// to it at its own addresses, with the handles that the other game's pool had given them; its player character, its
// GUIs' controls and its room are its own; the sprite cache reads the dynamic sprites that came to it and no longer
// those that left, the sprite file's sprites keep the infos that the cache gave them; the addresses that the engine
// exports (the handles' lists, the game state, the palette) and the elements' addresses do not move; the voice pack's
// lip-sync lines and the script objects "system" and "mouse" stay.
// This is the guard of Game::ExchangeContents (PLAN.md 5.14): every statement of it that exchanges, rebinds or fixes
// up something, taken out, fails this test or ExchangeMovesTheScriptsGlobalData. A member added to Game is changed in
// ChangeEveryGroup and printed in ContentLines, or expected to stay, here.
TEST_F(GameEntities, ExchangedGamesHoldEachOthersContents)
{
    EngineServices &services = EngineServices::Current();
    Game &first = Game::Current();
    StartWithSpriteFile();
    pool.Reset();
    StartWholeGame(first);
    Game second(Definition());
    {
        // the second game's pool gives its static objects other handles than the first's
        CurrentGameScope scope(second);
        for (int i = 0; i < 5; ++i)
            ccAddObjectReference(ScriptUserObject::Create(AGS::RTTI::NoType, 8).Handle());
    }
    StartWholeGame(second);
    ChangeEveryGroup(first, 1);
    {
        CurrentGameScope scope(second);
        ChangeEveryGroup(second, 2);
    }
    // a video's slot in each, without a control (making one opens the video core); taken away before the games end
    first.Videos.Controls.emplace(1, nullptr);
    second.Videos.Controls.emplace(2, nullptr);
    // the cache writes a sprite file's sprite's info into the table attached to it, the first game's here: the other
    // table is stale for a sprite loaded since
    second.SpriteInfos[kKeepDepthSprite].Width = 0;
    // what is not the play-through's and stays: the voice pack's lip-sync lines, the script's "system" and "mouse"
    first.LipSync.Lines.resize(3);
    first.LipSync.NumLines = 3;
    first.ScSystem.width = 320;
    first.ScMouse.x = 7;
    const std::string first_contents = ContentLines(first);
    const std::string second_contents = ContentLines(second);
    ASSERT_NE(first_contents, second_contents);
    const ScriptHandles second_handles = second.Handles;
    std::vector<int> second_control_handles;
    for (const std::vector<int> &controls : second.Handles.GuiControls)
        second_control_handles.insert(second_control_handles.end(), controls.begin(), controls.end());
    ASSERT_NE(first.Handles.Characters, second_handles.Characters);
    Room *second_room = &second.GetRoom();
    std::vector<std::pair<sprkey_t, Bitmap *>> second_sprites;
    second.DynamicSprites.ForEachSlot([&second_sprites](sprkey_t slot, Bitmap *bitmap)
                                      { second_sprites.emplace_back(slot, bitmap); });
    ASSERT_FALSE(second_sprites.empty());
    std::vector<sprkey_t> second_only_slots;
    for (const auto &sprite : second_sprites)
    {
        if (!first.DynamicSprites.Has(sprite.first))
            second_only_slots.push_back(sprite.first);
    }
    ASSERT_FALSE(second_only_slots.empty());
    const int *exported_handles = first.Handles.Characters.data();
    const int *exported_handle = &first.Handles.Characters[1];
    const int *exported_control = &first.Handles.GuiControls[1][0];
    const GameState *exported_state = &first.Play;
    const RGB *exported_palette = &first.Palette[0];
    const Character *character = &first.Characters[0];
    const GUIButton *button = &first.GuiButtons[1];
    const AudioClip *clip = &first.AudioClips[2];

    first.ExchangeContents(second);
    EXPECT_EQ("", DiffLines(second_contents, ContentLines(first)));
    EXPECT_EQ("", DiffLines(first_contents, ContentLines(second)));
    EXPECT_EQ(&first, &Game::Current());
    // the rooms, before anything else makes a game current, which sets Room::Current()
    EXPECT_EQ(second_room, &first.GetRoom());
    EXPECT_EQ(&first.GetRoom(), &Room::Current());
    EXPECT_EQ(exported_handles, first.Handles.Characters.data());
    EXPECT_EQ(exported_handle, &first.Handles.Characters[1]);
    EXPECT_EQ(exported_control, &first.Handles.GuiControls[1][0]);
    EXPECT_EQ(exported_state, &first.Play);
    EXPECT_EQ(exported_palette, &first.Palette[0]);
    EXPECT_EQ(character, &first.Characters[0]);
    EXPECT_EQ(button, &first.GuiButtons[1]);
    EXPECT_EQ(clip, &first.AudioClips[2]);
    // the pools
    ExpectHandlesResolveInGame(first);
    for (size_t i = 0; i < first.Characters.size(); ++i)
        EXPECT_EQ(second_handles.Characters[i], ccGetObjectHandleFromAddress(&first.Characters[i]))
            << "character " << i;
    for (size_t i = 0; i < first.AudioClips.size(); ++i)
        EXPECT_EQ(second_handles.AudioClips[i], ccGetObjectHandleFromAddress(&first.AudioClips[i])) << "clip " << i;
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        EXPECT_EQ(second_handles.Regions[i], ccGetObjectHandleFromAddress(&first.ScRegions[i])) << "region " << i;
    std::vector<int> control_handles;
    for (const GUIMain &gui : first.Guis)
    {
        for (int c = 0; c < gui.GetControlCount(); ++c)
            control_handles.push_back(ccGetObjectHandleFromAddress(gui.GetControl(c)));
    }
    EXPECT_EQ(second_control_handles, control_handles);
    {
        CurrentGameScope scope(second);
        ExpectHandlesResolveInGame(second);
    }
    // the pointers into the game
    EXPECT_EQ(&first.Characters[2], first.PlayerChar);
    EXPECT_EQ(&first.Characters[2], first.Speech.FaceTalkChar);
    EXPECT_EQ(&second.Characters[1], second.Speech.FaceTalkChar);
    for (int g = 0; g < kGuiCount; ++g)
        ExpectGuiLinkedToTheLiveControls(g);
    // the sprites
    EXPECT_EQ(&first.SpriteInfos, services.Sprites.GetSpriteInfos());
    for (const auto &sprite : second_sprites)
    {
        EXPECT_EQ(sprite.second, services.Sprites[sprite.first]) << "sprite " << sprite.first;
        EXPECT_EQ(sprite.second->GetWidth(), first.SpriteInfos[sprite.first].Width) << "sprite " << sprite.first;
    }
    EXPECT_EQ(kFileSpriteSize, first.SpriteInfos[kKeepDepthSprite].Width);
    EXPECT_TRUE(services.Sprites.IsAssetSprite(kKeepDepthSprite));
    // what stays
    EXPECT_EQ(3u, first.LipSync.Lines.size());
    EXPECT_EQ(3, first.LipSync.NumLines);
    EXPECT_TRUE(second.LipSync.Lines.empty());
    EXPECT_EQ(320, first.ScSystem.width);
    EXPECT_EQ(0, second.ScSystem.width);
    EXPECT_EQ(7, first.ScMouse.x);

    first.ExchangeContents(second);
    EXPECT_EQ("", DiffLines(first_contents, ContentLines(first)));
    EXPECT_EQ("", DiffLines(second_contents, ContentLines(second)));
    EXPECT_EQ(&first.GetRoom(), &Room::Current());
    ExpectHandlesResolveInGame(first);
    for (int g = 0; g < kGuiCount; ++g)
        ExpectGuiLinkedToTheLiveControls(g);
    // the cache has given up the slots of the dynamic sprites that went back to the second game
    for (sprkey_t slot : second_only_slots)
        EXPECT_FALSE(services.Sprites.DoesSpriteExist(slot)) << "sprite " << slot;
    EXPECT_EQ(kFileSpriteSize, first.SpriteInfos[kKeepDepthSprite].Width);
    first.Videos.Controls.clear();
    second.Videos.Controls.clear();
    EndGame(second);
}

// The scripts' global data: the running game's, in its script instances, goes to the other game's image
// (Game::ScriptData) and the other's into the instances, their compiled data if the other game is new; a module that
// the image does not hold gets its compiled data. Small scripts compiled for the test, the instances made from them as
// the engine makes them (CreateRuntimeScripts), not linked.
namespace
{

// A small script compiled for a test, named as the game's modules are
std::unique_ptr<ccScript> CompileScript(const std::string &name, const std::string &source)
{
    AGS::MessageHandler mh;
    std::unique_ptr<ccScript> compiled(ccCompileText(source, name, SCOPT_EXPORTALL | SCOPT_UTF8, mh));
    EXPECT_TRUE(compiled) << name << ": " << mh.GetError().Message;
    if (compiled)
        compiled->scriptname = name;
    return compiled;
}

// Gives the game the script instances of its definition's global script and modules, as the engine makes them
// (CreateRuntimeScripts), not linked; DropScriptInstances takes them away again
void MakeScriptInstances(Game &game)
{
    const GameDef &game_def = game.Def();
    game.Scripts.Global = RuntimeScript::Create(game_def.GlobalScript.get());
    for (const auto &module : game_def.ScriptModules)
        game.Scripts.Modules.push_back(RuntimeScript::Create(module.get()));
    game.Scripts.NumModules = game.Scripts.Modules.size();
}

void DropScriptInstances(Game &game)
{
    game.Scripts.Global.reset();
    game.Scripts.Modules.clear();
    game.Scripts.NumModules = 0;
}

} // namespace

TEST_F(GameEntities, ExchangeMovesTheScriptsGlobalData)
{
    Game &first = Game::Current();
    GameDef &def = Definition();
    def.GlobalScript = CompileScript("GlobalScript.asc", "int g = 3; int h = 4;");
    def.ScriptModules.clear();
    def.ScriptModules.push_back(CompileScript("ModuleA.asc", "int a = 5;"));
    def.ScriptModules.push_back(CompileScript("ModuleB.asc", "int b[2] = {6, 7};"));
    def.ScriptModuleNames = {"ModuleA.asc", "ModuleB.asc"};
    ASSERT_TRUE(def.GlobalScript && def.ScriptModules[0] && def.ScriptModules[1]);
    pool.Reset();
    StartWholeGame(first);
    MakeScriptInstances(first);
    ASSERT_TRUE(first.Scripts.Global && first.Scripts.Modules[0] && first.Scripts.Modules[1]);
    RuntimeScript &global = *first.Scripts.Global;
    RuntimeScript &module_a = *first.Scripts.Modules[0];
    RuntimeScript &module_b = *first.Scripts.Modules[1];
    Game second(Definition());
    StartWholeGame(second);
    EXPECT_FALSE(second.ScriptData.Held);

    // the first game during play
    auto bytes_of = [](const std::vector<uint8_t> &data, uint8_t value)
    {
        std::vector<uint8_t> changed(data.size(), value);
        return changed;
    };
    global.CopyGlobalData(bytes_of(global.GetGlobalData(), 11));
    module_a.CopyGlobalData(bytes_of(module_a.GetGlobalData(), 12));
    module_b.CopyGlobalData(bytes_of(module_b.GetGlobalData(), 13));
    const ScriptDataImage first_data = CaptureScriptData(first.Scripts);

    // the second game is new: the instances get the compiled data, the second game holds the first's
    first.ExchangeContents(second);
    EXPECT_EQ(def.GlobalScript->globaldata, global.GetGlobalData());
    EXPECT_EQ(def.ScriptModules[0]->globaldata, module_a.GetGlobalData());
    EXPECT_EQ(def.ScriptModules[1]->globaldata, module_b.GetGlobalData());
    EXPECT_TRUE(second.ScriptData.Held);
    EXPECT_EQ(first_data.Global, second.ScriptData.Global);
    EXPECT_EQ(first_data.Modules, second.ScriptData.Modules);
    EXPECT_FALSE(first.ScriptData.Held);

    // the second game during play, and back: each gets its own
    module_a.CopyGlobalData(bytes_of(module_a.GetGlobalData(), 22));
    const ScriptDataImage second_data = CaptureScriptData(first.Scripts);
    first.ExchangeContents(second);
    EXPECT_EQ(first_data.Global, global.GetGlobalData());
    EXPECT_EQ(first_data.Modules.at("ModuleA.asc"), module_a.GetGlobalData());
    EXPECT_EQ(first_data.Modules.at("ModuleB.asc"), module_b.GetGlobalData());
    EXPECT_EQ(second_data.Global, second.ScriptData.Global);
    EXPECT_EQ(second_data.Modules, second.ScriptData.Modules);

    // an image without a module: the module gets its compiled data
    second.ScriptData.Modules.erase("ModuleB.asc");
    first.ExchangeContents(second);
    EXPECT_EQ(second_data.Global, global.GetGlobalData());
    EXPECT_EQ(second_data.Modules.at("ModuleA.asc"), module_a.GetGlobalData());
    EXPECT_EQ(def.ScriptModules[1]->globaldata, module_b.GetGlobalData());

    DropScriptInstances(first);
    EndGame(second);
}

// A save cut short is refused while it is read into the second game, and the running game goes on as it was (PLAN.md
// 5.11: "a test restores a truncated save and the game goes on"). Cut in the game state, in the dynamic sprites, in the
// overlays, at the start and in the middle of the managed pool, and before the list's end: RestoreGameState returns an
// error, and the game is the current one with the same contents (its fields by their tables, its values, its room, its
// overlays, its dynamic sprites' bitmaps by address: ContentLines), its handles resolve to its own objects, its script
// objects are where they were, the sprite cache reads its sprites, and the script system has the same symbols.
TEST_F(GameEntities, TruncatedSaveLeavesTheRunningGameAsItWas)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    StartWithSpriteFile();
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    // the game during play: its characters, a dynamic sprite that a script object holds, an overlay with a sprite of
    // its own, a script object of the script's
    for (Character &ch : game.Characters)
    {
        // but the script name, and the index, under which the managed pool's reader registers the character (it
        // trusts the saved one)
        const String script_name = ch.ScriptName;
        const int id = ch.ID;
        AlterParts<CharacterDef, CharacterState>(ch, FieldRole::Saved);
        ch.ScriptName = script_name;
        ch.ID = id;
    }
    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(8, 8, 32));
    ASSERT_GT(slot, 0);
    auto *sprite_object = new ScriptDynamicSprite(slot);
    const int sprite_handle = ccGetObjectHandleFromAddress(sprite_object);
    ccAddObjectReference(sprite_handle);
    add_screen_overlay(false, 5, 6, OVER_CUSTOM, std::make_unique<Bitmap>(4, 4, 32));
    const int user_handle = ScriptUserObject::Create(AGS::RTTI::NoType, 8).Handle();
    ccAddObjectReference(user_handle);
    void *user_object = pool.HandleToAddress(user_handle);
    const SaveCmpSelection cmp = static_cast<SaveCmpSelection>(
        kSaveCmp_GameState | kSaveCmp_Characters | kSaveCmp_DynamicSprites | kSaveCmp_Overlays | kSaveCmp_Scripts);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(cmp, saved, error)) << error;
    const std::string before = ContentLines(game);
    const size_t symbols = SymbolCount();
    Bitmap *sprite_bitmap = game.DynamicSprites.Get(slot);
    ASSERT_NE(nullptr, sprite_bitmap);

    // the places to cut: a little into the data of blocks (after the opening tag and the block's header of four int32),
    // the middle of the managed pool's data, the byte before the list's closing tag
    std::vector<size_t> cuts;
    for (const char *name : {"Game State", "Dynamic Sprites", "Overlays", "Managed Pool"})
    {
        const std::string tag = std::string("<") + name + ">";
        const auto at = std::search(saved.begin(), saved.end(), tag.begin(), tag.end());
        ASSERT_NE(saved.end(), at) << name;
        cuts.push_back(static_cast<size_t>(at - saved.begin()) + tag.size() + 4 * sizeof(int32_t) + 10);
    }
    const std::vector<uint8_t> pool_data = BlockData(saved, "Managed Pool");
    ASSERT_FALSE(pool_data.empty());
    const std::string pool_tag = "<Managed Pool>";
    const auto pool_at = std::search(saved.begin(), saved.end(), pool_tag.begin(), pool_tag.end());
    cuts.push_back(static_cast<size_t>(pool_at - saved.begin()) + pool_tag.size() + 4 * sizeof(int32_t) +
                   pool_data.size() / 2);
    cuts.push_back(saved.size() - 1);

    const bool clip_controls = GUI::Options.ClipControls;
    const int gui_color_depth = GUI::Context.GameColorDepth;
    GUI::Options.ClipControls = true;
    GUI::Context.GameColorDepth = 32;
    for (size_t cut : cuts)
    {
        SCOPED_TRACE(testing::Message() << "cut at " << cut << " of " << saved.size());
        ASSERT_LT(cut, saved.size());
        const std::vector<uint8_t> truncated(saved.begin(), saved.begin() + static_cast<std::ptrdiff_t>(cut));
        Stream in(std::make_unique<VectorStream>(truncated));
        SavegameDescription desc;
        HSaveError err = RestoreGameState(&in, SaveDataFormat(), desc, kSaveCmp_All);
        EXPECT_FALSE(static_cast<bool>(err));
        EXPECT_EQ(&game, &Game::Current());
        EXPECT_EQ(before, ContentLines(game));
        ExpectHandlesResolveInGame(game);
        EXPECT_EQ(user_object, pool.HandleToAddress(user_handle));
        EXPECT_EQ(static_cast<void *>(sprite_object), pool.HandleToAddress(sprite_handle));
        EXPECT_EQ(&game.SpriteInfos, services.Sprites.GetSpriteInfos());
        EXPECT_EQ(sprite_bitmap, services.Sprites[slot]);
        EXPECT_EQ(symbols, SymbolCount());
    }
    GUI::Context.GameColorDepth = gui_color_depth;
    GUI::Options.ClipControls = clip_controls;
}

// A save whose blocks of bytes hold a number that the block's data cannot back is refused while it is read into the
// second game, with the number named, and the running game goes on as it was (found by the save reader's fuzz target,
// PLAN.md 5.13; each number is the smallest past the bound): a count of dynamic sprites, of script modules or of RTTI
// locations larger than the block's bytes can hold, a top sprite slot past the game's sprites by kMaxSavedSlots (65536)
// or more, a sprite entry's slot above the top one. The
// readers made their lists as long as these numbers (gigabytes) or looped over them.
TEST_F(GameEntities, NumbersThatTheBlockCannotBackRefuseTheRestore)
{
    Game &game = Game::Current();
    StartWithSpriteFile();
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    ASSERT_GT(add_dynamic_sprite(std::make_unique<Bitmap>(4, 4, 32)), 0);
    const SaveCmpSelection cmp =
        static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_DynamicSprites | kSaveCmp_Scripts);
    std::vector<uint8_t> plain;
    std::string error;
    ASSERT_TRUE(Save(cmp, plain, error)) << error;
    const auto int32_at = [](const std::vector<uint8_t> &bytes, size_t pos)
    {
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
            value |= static_cast<uint32_t>(bytes[pos + i]) << (i * 8);
        return static_cast<int32_t>(value);
    };
    struct Damage
    {
        const char *Block;
        size_t Offset; // in the block's data
        int64_t Value;
        std::string Message;
    };
    std::vector<Damage> damages;
    size_t header_pos = 0, data_pos = 0, data_size = 0;
    ASSERT_TRUE(FindBlock(plain, "Dynamic Sprites", header_pos, data_pos, data_size));
    const int64_t sprite_count = static_cast<int64_t>(data_size / 20 + 1);
    const int64_t top_slot = static_cast<int64_t>(game.Def().SpriteInfos.size()) + 65536;
    const int32_t saved_top = int32_at(plain, data_pos + 4);
    damages.push_back(
        {"Dynamic Sprites", 0, sprite_count,
         String::FromFormat("Dynamic sprites: a count of %lld", static_cast<long long>(sprite_count)).GetCStr()});
    damages.push_back(
        {"Dynamic Sprites", 4, top_slot,
         String::FromFormat("Dynamic sprites: a top slot of %lld", static_cast<long long>(top_slot)).GetCStr()});
    damages.push_back({"Dynamic Sprites", 8, saved_top + 1,
                       String::FromFormat("Dynamic sprites: entry 0 has slot %d", saved_top + 1).GetCStr()});
    ASSERT_TRUE(FindBlock(plain, "Script Modules", header_pos, data_pos, data_size));
    const size_t modules_at = sizeof(int32_t) + static_cast<size_t>(int32_at(plain, data_pos));
    const int64_t module_count = static_cast<int64_t>(data_size / 8 + 1);
    damages.push_back(
        {"Script Modules", modules_at, module_count,
         String::FromFormat("Script modules: a count of %lld", static_cast<long long>(module_count)).GetCStr()});
    ASSERT_TRUE(FindBlock(plain, "RTTI", header_pos, data_pos, data_size));
    const int64_t location_count = static_cast<int64_t>(data_size / 5 + 1);
    damages.push_back(
        {"RTTI", 0, location_count,
         String::FromFormat("RTTI locations: a count of %lld", static_cast<long long>(location_count)).GetCStr()});

    const std::string before = ContentLines(game);
    const bool clip_controls = GUI::Options.ClipControls;
    const int gui_color_depth = GUI::Context.GameColorDepth;
    GUI::Options.ClipControls = true;
    GUI::Context.GameColorDepth = 32;
    for (const Damage &damage : damages)
    {
        SCOPED_TRACE(damage.Message);
        std::vector<uint8_t> bytes = plain;
        ASSERT_TRUE(FindBlock(bytes, damage.Block, header_pos, data_pos, data_size));
        const size_t at = data_pos + damage.Offset;
        ASSERT_LE(at + sizeof(int32_t), bytes.size());
        for (int i = 0; i < 4; ++i)
            bytes[at + i] = static_cast<uint8_t>(static_cast<uint64_t>(damage.Value) >> (i * 8));
        Stream in(std::make_unique<VectorStream>(bytes));
        SavegameDescription desc;
        HSaveError err = RestoreGameState(&in, SaveDataFormat(), desc, kSaveCmp_All);
        ASSERT_FALSE(static_cast<bool>(err));
        EXPECT_NE(std::string::npos, std::string(err->FullMessage().GetCStr()).find(damage.Message))
            << err->FullMessage().GetCStr();
        EXPECT_EQ(&game, &Game::Current());
        EXPECT_EQ(before, ContentLines(game));
    }
    GUI::Context.GameColorDepth = gui_color_depth;
    GUI::Options.ClipControls = clip_controls;
}

// A restore takes the saved values from the save: the saved fields of the game state, the game's paused level and the
// options, which the "Game State" block holds (among them the last wait's result, the location of the cursor that
// Mouse.SaveCursorUntilItLeaves saved and the portrait swap's two characters); what no block holds has a new game's
// values
TEST_F(GameEntities, RestoreTakesTheSaveAndKeepsWhatNoSaveHoldsYet)
{
    Game &game = Game::Current();
    StartForRestore();
    game.Play.UsedMode = 3;
    game.Play.TextReadingSpeed = 21;
    game.Paused = 1;
    game.Options[OPT_DIALOGGAP] = 5;
    game.Options[OPT_TURNORDERPRIORITY] = 0;
    // a wait skipped by a key; a script that calls Mouse.SaveCursorUntilItLeaves at every frame over object 2, whose
    // cursor comes back when the mouse leaves it; two characters that spoke with Sierra-style portraits
    game.Play.SetWaitSkipResult(SKIP_KEYPRESS, 65);
    game.Play.LocationNameSaveCursor = SceneLocationRef(LOCTYPE_OBJ, 2);
    game.Play.RestoreCursorModeTo = 1;
    game.Play.SwapPortraitLastCharacter = 1;
    game.Play.SwapPortraitLastLastCharacter = 2;
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;

    // after the save: the saved values change, the kept ones, and values that no save holds
    game.Play.UsedMode = 4;
    game.Play.TextReadingSpeed = 22;
    game.Paused = 0;
    game.Options[OPT_DIALOGGAP] = 6;
    game.Options[OPT_TURNORDERPRIORITY] = 1;
    game.Play.SetWaitSkipResult(SKIP_MOUSECLICK, 1);
    game.Play.LocationNameSaveCursor = SceneLocationRef(LOCTYPE_HOTSPOT, 3);
    game.Play.SwapPortraitLastCharacter = 0;
    game.Play.SwapPortraitLastLastCharacter = 1;
    game.RoomChange.Pos = 1005;

    HSaveError err = RestoreIntoTheRunningGame(saved, kSaveCmp_GameState);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(3, game.Play.UsedMode);
    EXPECT_EQ(21, game.Play.TextReadingSpeed);
    EXPECT_EQ(1, game.Paused);
    EXPECT_EQ(5, game.Options[OPT_DIALOGGAP]);
    EXPECT_EQ(0, game.Options[OPT_TURNORDERPRIORITY]);
    // Game.BlockingWaitSkipped
    EXPECT_EQ(SKIP_KEYPRESS, game.Play.WaitSkippedBy);
    EXPECT_EQ(65, game.Play.WaitSkippedByData);
    // the location gives the saved cursor its meaning: the update gives the cursor back when the mouse leaves it, and
    // Mouse.SaveCursorUntilItLeaves saves again only over another location. Without it, a script that calls
    // SaveCursorUntilItLeaves at every frame over a hotspot and then sets a hover cursor would, after a restore, save the
    // hover cursor as the one to go back to
    EXPECT_TRUE(SceneLocationRef(LOCTYPE_OBJ, 2) == game.Play.LocationNameSaveCursor);
    EXPECT_EQ(1, game.Play.RestoreCursorModeTo);
    EXPECT_EQ(1, game.Play.SwapPortraitLastCharacter);
    EXPECT_EQ(2, game.Play.SwapPortraitLastLastCharacter);
    EXPECT_EQ(0, game.RoomChange.Pos);
}

// A restore gives each room camera its saved shader, as it gives each viewport its own: the "Game State" block's reader
// puts both into RestoredData, and RestoreViewportsAndCameras applies them once the restored room is loaded. The handle
// is taken as the save holds it: the save's managed pool counts the reference the camera holds (Camera.Shader takes one,
// ccReplaceObjectHandle), as it counts the viewport's.
TEST_F(GameEntities, RestoredCameraTakesItsSavedShader)
{
    Game &game = Game::Current();
    StartForRestore();
    ASSERT_GT(game.Viewports.GetRoomCameraCount(), 0);
    ASSERT_GT(game.Viewports.GetRoomViewportCount(), 0);
    const PCamera cam = game.Viewports.GetRoomCamera(0);
    const PViewport view = game.Viewports.GetRoomViewport(0);
    // the shaders as Camera.Shader and Viewport.Shader set them; the numbers stand for a shader instance and its handle
    // (no shader is made: the block holds the numbers)
    cam->SetShader(3, 17);
    view->SetShader(4, 18);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;
    cam->SetShader(0, 0);
    view->SetShader(0, 0);

    RestoredData r_data;
    {
        EmptyScripts scripts(game);
        std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
        HSaveError err = ReadIntoNewGame(saved, kSaveCmp_GameState, r_data, *incoming);
        EndGame(*incoming);
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    }
    ASSERT_EQ(static_cast<size_t>(game.Viewports.GetRoomCameraCount()), r_data.Cameras.size());
    ASSERT_EQ(static_cast<size_t>(game.Viewports.GetRoomViewportCount()), r_data.Viewports.size());
    RestoreViewportsAndCameras(game, r_data);
    EXPECT_EQ(3, cam->GetShaderID());
    EXPECT_EQ(17, cam->GetShaderHandle());
    EXPECT_EQ(4, view->GetShaderID());
    EXPECT_EQ(18, view->GetShaderHandle());
    // the handles stand for no object of the pool: the game's end must not release them
    cam->SetShader(0, 0);
    view->SetShader(0, 0);
}

// A save whose cursor, the look or the mode that the "Game State" block holds, is not one of the game's cursors is
// refused while it is read into the game aside (ReadSaveIntoGame), before the games exchange their contents: the
// restored game would be entered with it (LoadRestoredRoom indexes the cursors with the look). The running game goes on
// as it was.
TEST_F(GameEntities, SaveWithACursorOutOfRangeIsRefused)
{
    Game &game = Game::Current();
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    const int cursor_count = static_cast<int>(game.MouseCursors.size());
    ASSERT_GT(cursor_count, 1);
    const int look = game.Cursor.Look;
    const int mode = game.Cursor.Mode;
    const struct
    {
        int Look;
        int Mode;
        std::string Message;
    } cases[] = {
        {cursor_count, mode, "The saved mouse cursor " + std::to_string(cursor_count) + " is out of range"},
        {-1, mode, "The saved mouse cursor -1 is out of range"},
        {look, cursor_count + 2, "The saved cursor mode " + std::to_string(cursor_count + 2) + " is out of range"},
        {look, -1, "The saved cursor mode -1 is out of range"},
    };
    const bool clip_controls = GUI::Options.ClipControls;
    const int gui_color_depth = GUI::Context.GameColorDepth;
    GUI::Options.ClipControls = true;
    GUI::Context.GameColorDepth = 32;
    for (const auto &bad : cases)
    {
        SCOPED_TRACE(bad.Message);
        game.Cursor.Look = bad.Look;
        game.Cursor.Mode = bad.Mode;
        std::vector<uint8_t> saved;
        std::string error;
        ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;
        game.Cursor.Look = look;
        game.Cursor.Mode = mode;
        const std::string before = ContentLines(game);

        Stream in(std::make_unique<VectorStream>(saved));
        SavegameDescription desc;
        HSaveError err = RestoreGameState(&in, SaveDataFormat(), desc, kSaveCmp_GameState);
        ASSERT_FALSE(err);
        EXPECT_EQ(kSvgErr_InconsistentData, err->Code());
        EXPECT_NE(std::string::npos, std::string(err->FullMessage().GetCStr()).find(bad.Message))
            << err->FullMessage().GetCStr();
        EXPECT_EQ(&game, &Game::Current());
        EXPECT_EQ(before, ContentLines(game));
    }
    GUI::Context.GameColorDepth = gui_color_depth;
    GUI::Options.ClipControls = clip_controls;
}

namespace
{

// The values of a game outside its tables that a restore gives a new game's values: the pending room change, the speech,
// the text layout, the built-in dialogs, the lip-sync position, the cursor's look and animation (but its graphic), the
// events and the room's draw signals; one line each
std::string UntabledPlayLines(Game &game)
{
    std::ostringstream text;
    const RoomChangeState &change = game.RoomChange;
    text << "RoomChange: " << change.InNewRoom << "," << change.NewRoomWas << "," << change.Pos << "," << change.X
         << "," << change.Y << "," << change.Loop << "," << change.PlaceOnWalkable << "\n";
    const SpeechState &speech = game.Speech;
    text << "Speech: " << speech.CharSpeaking << "," << speech.CharSpeakingAnim << "," << speech.SaidSpeechLine << ","
         << speech.SaidText << "," << speech.FaceTalking << "," << speech.FaceTalkView << "," << speech.FaceTalkWait
         << "," << speech.FaceTalkFrame << "," << speech.FaceTalkLoop << "," << speech.FaceTalkRepeat << ","
         << speech.FaceTalkAllowBlink << "," << speech.FaceTalkBlinkLoop << ","
         << (speech.FaceTalkChar ? speech.FaceTalkChar - game.Characters.data() : -1) << ","
         << speech.Qfg4OverridePlacementX << "," << speech.Qfg4OverridePlacementY << "\n";
    text << "TextLayout: " << game.TextLayout.LongestLine << "," << game.TextLayout.SourceTextLength << "\n";
    const BuiltinDialogState &dialogs = game.BuiltinDialogs;
    text << "BuiltinDialogs: " << dialogs.TopWindowHandle << "," << dialogs.ButtonFont << "," << dialogs.Font << ","
         << dialogs.PostedMessage << "," << dialogs.WinX << "," << dialogs.WinY << "\n";
    text << "LipSync: " << game.LipSync.LoopsPerCharacter << "," << game.LipSync.CurLine << ","
         << game.LipSync.CurLinePhoneme << "\n";
    const CursorState &cursor = game.Cursor;
    text << "Cursor: " << cursor.Mode << "," << cursor.Look << "," << cursor.HotX << "," << cursor.HotY << ","
         << cursor.Frame << "," << cursor.Delay << "," << cursor.LastX << "," << cursor.LastY << "\n";
    const EventState &events = game.Events;
    text << "Events: " << events.Queue.size() << "," << events.InEntersScreen << "," << events.DoneAsError << ","
         << events.InLeavesScreen << "\n";
    text << "Room: " << game.GetRoom().BgJustChanged << "," << game.GetRoom().WalkBehindBaselinesChanged << "\n";
    return text.str();
}

} // namespace

// KeepAcrossRestore gives the incoming game the running game's values that the save does not hold: two options,
// OPT_SAVECOMPONENTSIGNORE and OPT_AUTOTRANSPARSERSAID; and nothing else: whatever the running game changed, stale values
// among them (a button's image offset, a pending room change, the cursor's frame, an event waiting), the incoming game
// equals a game started as it was but for those, by the tables (DiffGames) and by the values without one
// (UntabledPlayLines)
TEST_F(GameEntities, KeepAcrossRestoreGivesWhatNoSaveHoldsYetAlone)
{
    Game &game = Game::Current();
    StartForRestore();
    // the options that the running game gives the incoming one
    const auto is_kept = [](int opt) { return opt == OPT_SAVECOMPONENTSIGNORE || opt == OPT_AUTOTRANSPARSERSAID; };
    // the incoming game, and one started as it was, to compare with
    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    StartWholeGame(*incoming);
    std::unique_ptr<Game> started = game.NewOnSameDefinition();
    StartWholeGame(*started);
    ASSERT_EQ("", DiffGames(*started, *incoming));
    ASSERT_EQ(UntabledPlayLines(*started), UntabledPlayLines(*incoming));

    // the running game during play: every field of its state, every option, a button's image offset (as its view
    // animation sets it), and the values without a table
    for (FieldRole role : {FieldRole::Saved, FieldRole::FromDefinition, FieldRole::Derived, FieldRole::Transient})
        AlterFields(game.Play, role);
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
        game.Options[opt] += 7;
    ASSERT_FALSE(game.GuiButtons.empty());
    game.GuiButtons[0].SetImages(0, 0, 0, kSprTf_None, 4, -2);
    game.RoomChange = {kEnterRoom_Normal, kEnterRoom_FirstTime, 1005, 10, 20, 2, true};
    game.Speech.SaidText = 1;
    game.Speech.FaceTalkChar = &game.Characters[2];
    game.TextLayout.LongestLine = 9;
    game.BuiltinDialogs.Font = 1;
    game.LipSync.CurLine = 3;
    game.Cursor.Mode = 2;
    game.Cursor.Look = 2;
    game.Cursor.HotX = 5;
    game.Cursor.Frame = 2;
    game.Cursor.Delay = 4;
    game.Cursor.LastX = 30;
    game.Events.Queue.resize(1);
    game.Events.InEntersScreen = true;
    game.Events.DoneAsError = true;
    game.Events.InLeavesScreen = 3;
    game.GetRoom().BgJustChanged = 1;
    game.GetRoom().WalkBehindBaselinesChanged = true;
    ASSERT_NE(UntabledPlayLines(*started), UntabledPlayLines(game));

    KeepAcrossRestore(game, *incoming);

    // what it keeps: the running game's
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
    {
        EXPECT_EQ(is_kept(opt) ? game.Options[opt] : started->Options[opt], incoming->Options[opt]) << "option " << opt;
    }
    // and nothing else: with those given to the game started as it was too, the two are equal
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
    {
        if (is_kept(opt))
            started->Options[opt] = game.Options[opt];
    }
    EXPECT_EQ("", DiffGames(*started, *incoming));
    EXPECT_EQ(UntabledPlayLines(*started), UntabledPlayLines(*incoming));
    std::vector<std::string> gui_lines;
    AddGuiLines(gui_lines, *incoming, *started);
    EXPECT_TRUE(gui_lines.empty()) << gui_lines.front();
    EndGame(*incoming);
    EndGame(*started);
}

// A save holds every option: an option above OPT_HIGHESTOPTION_321 that a script may set comes back from it; a
// restricted one (GameDef::GetRestrictedOptions) keeps the game's value; OPT_SAVECOMPONENTSIGNORE and
// OPT_AUTOTRANSPARSERSAID are the running game's (KeepAcrossRestore)
TEST_F(GameEntities, OptionsComeBackFromASaveButTheRestrictedAndTheKeptOnes)
{
    Game &game = Game::Current();
    StartForRestore();
    const int restricted = OPT_BASESCRIPTAPI;
    const auto restricted_opts = GameDef::GetRestrictedOptions();
    ASSERT_NE(restricted_opts.end(), std::find(restricted_opts.begin(), restricted_opts.end(), restricted));
    const int definition_value = game.Def().Options[restricted];
    game.Options[OPT_TURNORDERPRIORITY] = 1;
    game.Options[restricted] = definition_value + 5;
    game.Options[OPT_SAVECOMPONENTSIGNORE] = 0;
    game.Options[OPT_AUTOTRANSPARSERSAID] = 0;
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GameState, saved, error)) << error;

    game.Options[OPT_TURNORDERPRIORITY] = 0;
    game.Options[restricted] = definition_value + 6;
    game.Options[OPT_SAVECOMPONENTSIGNORE] = kSaveCmp_Plugins;
    game.Options[OPT_AUTOTRANSPARSERSAID] = 1;
    HSaveError err = RestoreIntoTheRunningGame(saved, kSaveCmp_GameState);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ(1, game.Options[OPT_TURNORDERPRIORITY]);
    EXPECT_EQ(definition_value, game.Options[restricted]);
    EXPECT_EQ(kSaveCmp_Plugins, game.Options[OPT_SAVECOMPONENTSIGNORE]);
    EXPECT_EQ(1, game.Options[OPT_AUTOTRANSPARSERSAID]);
}

// The components that a restore does not take from the save (the game's OPT_SAVECOMPONENTSIGNORE) keep the running
// game's state: written from the running game and read into the new game by the same component code. The cursors and
// the views here (the GUI is the restore_flow test's), with the dialogs taken from the save.
TEST_F(GameEntities, ComponentsNotRestoredKeepTheRunningGamesState)
{
    Game &game = Game::Current();
    StartForRestore();
    MouseCursor &cursor = game.MouseCursors[kLookCursor];
    ViewFrame &frame = game.Views[kFramedView].Loops[1].Frames[1];
    DialogOption &option = game.Dialogs[1].Options[1];
    cursor.Sprite = 61;
    frame.Delay = 5;
    option.Flags = DFLG_ON;
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(static_cast<SaveCmpSelection>(kSaveCmp_Cursors | kSaveCmp_Views | kSaveCmp_Dialogs), saved, error))
        << error;
    cursor.Sprite = 62;
    frame.Delay = 6;
    option.Flags = DFLG_OFFPERM;

    HSaveError err = RestoreIntoTheRunningGame(saved, kSaveCmp_Dialogs);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    // looked up again: the exchange keeps the addresses of the lists' elements (a cursor), not of the lists inside them
    // (a view's frames, a dialog's options)
    EXPECT_EQ(62, game.MouseCursors[kLookCursor].Sprite);
    EXPECT_EQ(6, game.Views[kFramedView].Loops[1].Frames[1].Delay);
    EXPECT_EQ(DFLG_ON, game.Dialogs[1].Options[1].Flags);
}

// The Derived rows of T's table, and of the bases named (Bases), in which the object has the value of fresh: a line each
template <typename T, typename... Bases>
std::string DerivedRowsAsIn(const T &object, const T &fresh)
{
    std::string lines;
    for (const FieldRow<T> &row : T::Fields())
    {
        if (row.Role == FieldRole::Derived && row.Ops && row.Ops->Equal(row.Address(object), row.Address(fresh)))
            lines += std::string(row.Name) + ": " + row.Ops->Print(row.Address(object)).GetCStr() + "\n";
    }
    ((lines += DerivedRowsAsIn<Bases>(static_cast<const Bases &>(object), static_cast<const Bases &>(fresh))), ...);
    return lines;
}

// A restore computes the derived fields of every character again (UpdateRestoredCharacters, from EnterRestoredGame,
// which a test cannot run: it loads the room file). Two characters in the displayed room get theirs from the update
// (update_character_scale; manual scaling, so that no room's scaling is read): one with a locked view with an offset and
// an anchor, a flipped frame of a sprite of its own size, a zoom above 100 with OPT_SCALECHAROFFSETS, a Z and a
// rotation; the other unlocked with a graphic offset, another frame and a zoom below 100. Every derived row of both
// differs from a new character's, and so does the graphic space. The save is read into a new game, whose characters
// have a new game's derived fields, and exchanged in (RestoreIntoTheRunningGame); the restore then gives both the saved
// game's derived fields and graphic space. A character outside the displayed room, which no update reached, gets the
// size of its frame's sprite and the frame's offsets; once it has no view (View -1), zeros.
TEST_F(GameEntities, RestoreComputesTheCharactersDerivedFieldsAgain)
{
    Game &game = Game::Current();
    StartWithSpriteFile();
    StartForRestore();
    Room &room = Room::Current();
    ASSERT_EQ(kFileSpriteSize, game.SpriteInfos[2].Width);
    ASSERT_EQ(kCursorSpriteHeight, game.SpriteInfos[kCursorSprite].Height);
    // the frames that the characters show, with sprites that the game has (MakeViews gives sprites past its table);
    // frame 1 of loop 1 is flipped (FrameFlags)
    game.Views[kFramedView].Loops[1].Frames[1].Sprite = kCursorSprite;
    game.Views[kFramedView].Loops[0].Frames[1].Sprite = 2;
    game.Views[kFramedView].Loops[1].Frames[0].Sprite = 3;
    game.Options[OPT_SCALECHAROFFSETS] = 1;
    const int displayed_room = 5;
    game.DisplayedRoom = displayed_room;
    const int locked = 0, unlocked = 1, outside = 2;
    for (int i : {locked, unlocked})
    {
        Character &ch = game.Characters[i];
        ch.Room = displayed_room;
        ch.set_enabled(true);
        ch.Flags |= CHF_MANUALSCALING;
        ch.X = 40 + i;
        ch.Y = 60 + i;
    }
    game.Characters[locked].SetLockedView(kFramedView, 1, 1, Pointf(0.25f, 0.75f), Point(5, -6));
    game.Characters[locked].Scale = ScaleFromPercent(150);
    game.Characters[locked].Z = 7;
    game.Characters[locked].Rotation = 30.f;
    game.Characters[unlocked].View = kFramedView;
    game.Characters[unlocked].Loop = 0;
    game.Characters[unlocked].Frame = 1;
    game.Characters[unlocked].GraphicOffset = Point(-3, 4);
    game.Characters[unlocked].Scale = ScaleFromPercent(50);
    game.Characters[outside].Room = displayed_room + 1;
    game.Characters[outside].View = kFramedView;
    game.Characters[outside].Loop = 1;
    game.Characters[outside].Frame = 0;
    for (int i : {locked, unlocked})
        update_character_scale(game, room, i);
    const Character fresh{};
    for (int i : {locked, unlocked})
    {
        SCOPED_TRACE(testing::Message() << "character " << i);
        const Character &ch = game.Characters[i];
        // a Derived row added later that the fixture leaves at its initializer fails here, by name
        EXPECT_EQ("",
                  (DerivedRowsAsIn<CharacterState, GraphicState, ViewAnimState, MoveState, FrameSoundState>(ch, fresh)))
            << "derived rows with a new character's value";
        EXPECT_FALSE(fresh.GetGraphicSpace().AABB() == ch.GetGraphicSpace().AABB());
    }
    const std::vector<Character> in_room = {game.Characters[locked], game.Characters[unlocked]};

    const SaveCmpSelection cmp =
        static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_Characters | kSaveCmp_Views);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(cmp, saved, error)) << error;
    HSaveError err = RestoreIntoTheRunningGame(saved, cmp);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    // the read and the exchange leave the new game's values
    EXPECT_EQ(0, game.Characters[locked].SpriteWidth);
    UpdateRestoredCharacters(game);
    const std::vector<Character> restored = {game.Characters[locked], game.Characters[unlocked]};
    std::string diff;
    DiffElements<CharacterDef>("character", in_room, restored, true, diff);
    DiffElements<CharacterState>("character", in_room, restored, true, diff);
    EXPECT_EQ("", diff);
    for (size_t i = 0; i < in_room.size(); ++i)
    {
        SCOPED_TRACE(testing::Message() << "character " << i);
        const GraphicSpace &was = in_room[i].GetGraphicSpace();
        const GraphicSpace &space = restored[i].GetGraphicSpace();
        EXPECT_TRUE(was.AABB() == space.AABB());
        EXPECT_TRUE(was.WorldToLocal(in_room[i].X, in_room[i].Y) == space.WorldToLocal(in_room[i].X, in_room[i].Y));
    }
    // outside the displayed room: the size of the frame's sprite (3) and the frame's offsets (frame 2 of MakeViews)
    const Character &away = game.Characters[outside];
    EXPECT_EQ(kFileSpriteSize, away.SpriteWidth);
    EXPECT_EQ(kFileSpriteSize, away.SpriteHeight);
    EXPECT_EQ(FrameXOffset(2), away.FrameOffsetX);
    EXPECT_EQ(FrameYOffset(2), away.FrameOffsetY);

    // without a view: no frame, so no sprite size and no frame offsets
    game.Characters[outside].View = -1;
    ASSERT_TRUE(Save(cmp, saved, error)) << error;
    err = RestoreIntoTheRunningGame(saved, cmp);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    UpdateRestoredCharacters(game);
    ASSERT_EQ(-1, away.View);
    EXPECT_EQ(0, away.SpriteWidth);
    EXPECT_EQ(0, away.SpriteHeight);
    EXPECT_EQ(0, away.FrameOffsetX);
    EXPECT_EQ(0, away.FrameOffsetY);
}

// The "Plugin Data" block is kept as bytes while a save is read into the new game: no plugin is
// asked to read it then. The restored game gives it to the plugins once it is the running one (EnterRestoredGame), and
// a refused restore gives them back what they wrote before it (ResumeGame): not run here, the tests have no plugin.
TEST_F(GameEntities, PluginDataIsKeptWhileTheSaveIsRead)
{
    Game &game = Game::Current();
    StartForRestore();
    EmptyScripts scripts(game);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_Plugins, saved, error)) << error;
    const std::vector<uint8_t> component = BlockData(saved, "Plugin Data");
    ASSERT_FALSE(component.empty());

    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    RestoredData r_data;
    HSaveError err = ReadIntoNewGame(saved, kSaveCmp_Plugins, r_data, *incoming);
    EndGame(*incoming);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_TRUE(r_data.HasPluginData);
    EXPECT_EQ(component, r_data.PluginData);
}

// A restart without a restart point (RestartGameFromDefinition) up to the new game's entry: a game started aside on the
// running game's definition and exchanged in makes the running game a new one. It equals a game newly started on the
// definition field by field; its scripts' global data is the compiled data; it has nothing of the game that ran (no
// overlay, dynamic sprite, room state, move list or button animation, no waiting event), and its handles resolve to its
// own objects. The values of the process and the screen (EngineServices) are not the game's, and stay.
TEST_F(GameEntities, GameExchangedInByARestartIsANewGame)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    GameDef &def = Definition();
    StartWithSpriteFile();
    def.GlobalScript = CompileScript("GlobalScript.asc", "int g = 3;");
    def.ScriptModules.clear();
    def.ScriptModules.push_back(CompileScript("ModuleA.asc", "int a[2] = {5, 6};"));
    def.ScriptModuleNames = {"ModuleA.asc"};
    ASSERT_TRUE(def.GlobalScript && def.ScriptModules[0]);
    pool.Reset();
    StartWholeGame(game);
    MakeScriptInstances(game);
    ASSERT_TRUE(game.Scripts.Global && game.Scripts.Modules[0]);
    // the game during play, its scripts' data too, and the process's values as leaving its room left them
    ChangeEveryGroup(game, 1);
    services.RoomChangeCount = 12;
    services.Screen.IsFadedOut = true;
    services.Screen.InRoomTransition = true;
    services.Screen.SavedViewportBitmap = std::make_unique<Bitmap>(3, 3, 32);
    const Bitmap *saved_frame = services.Screen.SavedViewportBitmap.get();
    services.EventClaimed = EVENT_INPROGRESS;
    services.GammaAdjustment = 80;
    game.Scripts.Global->CopyGlobalData(std::vector<uint8_t>(game.Scripts.Global->GetGlobalData().size(), 11));
    game.Scripts.Modules[0]->CopyGlobalData(std::vector<uint8_t>(game.Scripts.Modules[0]->GetGlobalData().size(), 12));
    const Room *room_was = &game.GetRoom();

    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    StartWholeGame(*incoming);
    game.ExchangeContents(*incoming);
    EndGame(*incoming);
    incoming.reset();

    Game fresh(Definition());
    StartWholeGame(fresh);
    EXPECT_EQ("", DiffGames(fresh, game));
    EXPECT_NE(room_was, &game.GetRoom());
    EXPECT_EQ(RoomStartLines(fresh.GetRoom()), RoomStartLines(game.GetRoom()));
    EXPECT_EQ(def.GlobalScript->globaldata, game.Scripts.Global->GetGlobalData());
    EXPECT_EQ(def.ScriptModules[0]->globaldata, game.Scripts.Modules[0]->GetGlobalData());
    for (int32_t id = 0; id < static_cast<int32_t>(game.Overlays.ByID.size()); ++id)
        EXPECT_FALSE(game.Overlays.ByID.IsInUse(id)) << "overlay " << id;
    size_t dynamic_sprites = 0;
    game.DynamicSprites.ForEachSlot([&dynamic_sprites](sprkey_t, Bitmap *) { dynamic_sprites++; });
    EXPECT_EQ(0u, dynamic_sprites);
    EXPECT_TRUE(game.DynamicSpriteSurfaces.empty());
    for (int i = 0; i < MAX_ROOMS; ++i)
        EXPECT_EQ(nullptr, game.RoomStates[i].get()) << "room " << i;
    EXPECT_EQ(fresh.MoveLists.Lists.size(), game.MoveLists.Lists.size());
    EXPECT_TRUE(game.ButtonAnimations.empty());
    EXPECT_TRUE(game.Events.Queue.empty());
    EXPECT_EQ(-1, game.Events.InLeavesScreen);
    ExpectHandlesResolveInGame(game);
    // the process's and the screen's
    EXPECT_EQ(12, services.RoomChangeCount);
    EXPECT_TRUE(services.Screen.IsFadedOut);
    EXPECT_TRUE(services.Screen.InRoomTransition);
    EXPECT_EQ(saved_frame, services.Screen.SavedViewportBitmap.get());
    EXPECT_EQ(EVENT_INPROGRESS, services.EventClaimed);
    EXPECT_EQ(80, services.GammaAdjustment);

    DropScriptInstances(game);
    EndGame(fresh);
}

// A game started from its definition (StartGame, as for a restore or a restart) has its characters' inventory lists made
// from what they hold (StartGameValues: FillInventoryLists): the player the starting items, the others none
TEST_F(GameEntities, StartedGameListsTheStartingItems)
{
    pool.Reset();
    MakeStartDefinition(Definition());
    Game second(Definition());
    StartWholeGame(second);
    ASSERT_EQ(1, second.PlayerCharacterID);
    EXPECT_EQ((std::vector<int>{0, 2}), second.Characters[1].Inventory);
    EXPECT_TRUE(second.Characters[0].Inventory.empty());
    EXPECT_TRUE(second.Characters[2].Inventory.empty());
    EndGame(second);
}

// The overlays of a restored game are read without being counted (ReadOverlaysBlock): restore_overlays counts them
// (GameState::OverlayCount), so that removing them all brings the count to 0, not below it
TEST_F(GameEntities, RestoredOverlaysAreCounted)
{
    Game &game = Game::Current();
    StartWithSpriteFile();
    StartForRestore();
    const int first =
        static_cast<int>(add_screen_overlay(false, 1, 2, OVER_CUSTOM, std::make_unique<Bitmap>(4, 4, 32)));
    const int second =
        static_cast<int>(add_screen_overlay(false, 3, 4, OVER_CUSTOM, std::make_unique<Bitmap>(4, 4, 32)));
    ASSERT_EQ(2, game.Play.OverlayCount);
    const SaveCmpSelection cmp =
        static_cast<SaveCmpSelection>(kSaveCmp_GameState | kSaveCmp_DynamicSprites | kSaveCmp_Overlays);
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(cmp, saved, error)) << error;

    HSaveError err = RestoreIntoTheRunningGame(saved, cmp);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    ASSERT_TRUE(game.Overlays.ByID.IsInUse(first));
    ASSERT_TRUE(game.Overlays.ByID.IsInUse(second));
    restore_overlays();
    EXPECT_EQ(2, game.Play.OverlayCount);
    remove_screen_overlay(first);
    EXPECT_EQ(1, game.Play.OverlayCount);
    remove_screen_overlay(second);
    EXPECT_EQ(0, game.Play.OverlayCount);
}

namespace
{

// The blocks of a whole save of a game without scripts: all but "Script Modules", "Managed Pool" and "RTTI";
// "Dynamic Sprites" once, as the engine selects it for a whole save
const SaveCmpSelection kWholeSaveBlocks =
    static_cast<SaveCmpSelection>(kSaveCmp_All & ~(kSaveCmp_Scripts | kSaveCmp_ObjectSprites));

// The values of a game that no field table holds, by name ("Options[3]", "Overlays[1].X"), each printed as the field
// tables print a value of its type (FieldValue)
using SaveValues = std::map<std::string, std::string>;

template <typename V>
void PutValue(SaveValues &values, const std::string &name, const V &value)
{
    values[name] = FieldValue<V>::Print(value).GetCStr();
}

// A bitmap as "<width>x<height>x<depth> <pixel at 0,0>"; "(null)" for none
std::string BitmapText(const Bitmap *bitmap)
{
    if (!bitmap)
        return "(null)";
    return std::to_string(bitmap->GetWidth()) + "x" + std::to_string(bitmap->GetHeight()) + "x" +
           std::to_string(bitmap->GetColorDepth()) + " " + std::to_string(bitmap->GetPixel(0, 0));
}

// The values of an object by the rows of its table, "<prefix><row>": for the lists whose objects one of the two games
// compared may not have (the other's value is then "(none)"). The rows of the bases named (Bases) are put in place of
// the base's row.
template <typename T, typename... Bases>
void PutFieldValues(SaveValues &values, const std::string &prefix, const T &object)
{
    for (const FieldRow<T> &row : T::Fields())
    {
        if (row.Role == FieldRole::Opaque || ((row.Ops == &FieldDetail::kBaseOps<Bases>) || ...))
            continue;
        values[prefix + row.Name] = row.Ops->Print(row.Address(object)).GetCStr();
    }
    (PutFieldValues(values, prefix, static_cast<const Bases &>(object)), ...);
}

// The overlays, their animations, the dynamic sprites and the move lists
void PutScreenValues(SaveValues &values, Game &game)
{
    for (int32_t id = 0; id < static_cast<int32_t>(game.Overlays.ByID.size()); ++id)
    {
        if (!game.Overlays.ByID.IsInUse(id))
            continue;
        PutFieldValues(values, "Overlays[" + std::to_string(id) + "].", game.Overlays.ByID[id].GetState());
    }
    for (size_t i = 0; i < game.Overlays.Animations.size(); ++i)
    {
        const AnimatedOverlay &anim = game.Overlays.Animations[i];
        if (anim.GetOverID() < 0)
            continue;
        PutFieldValues<AnimatedOverlayState, ViewAnimState>(values, "OverlayAnimations[" + std::to_string(i) + "].",
                                                            anim.GetState());
    }
    game.DynamicSprites.ForEachSlot(
        [&values, &game](sprkey_t slot, Bitmap *bitmap)
        {
            values["DynamicSprites[" + std::to_string(slot) + "]"] = BitmapText(bitmap);
            PutValue(values, "SpriteInfos[" + std::to_string(slot) + "].Flags", game.SpriteInfos[slot].Flags);
        });
    for (size_t i = 0; i < game.MoveLists.Lists.size(); ++i)
        PutFieldValues(values, "MoveLists[" + std::to_string(i) + "].", game.MoveLists.Lists[i]);
}

// What the reader keeps aside in RestoredData, for the engine to apply once the restored game is entered
void PutRestoredDataValues(SaveValues &values, const RestoredData &r_data)
{
    const std::string prefix = "RestoredData.";
    PutValue(values, prefix + "FPS", r_data.FPS);
    PutValue(values, prefix + "LoopCounter", r_data.LoopCounter);
    PutValue(values, prefix + "CursorMode", r_data.CursorMode);
    PutValue(values, prefix + "CursorID", r_data.CursorID);
    for (size_t i = 0; i < r_data.Cameras.size(); ++i)
    {
        const RestoredData::CameraData &cam = r_data.Cameras[i];
        const std::string name = prefix + "Cameras[" + std::to_string(i) + "].";
        PutValue(values, name + "ID", cam.ID);
        PutValue(values, name + "Flags", cam.Flags);
        PutValue(values, name + "Rect", RectWH(cam.Left, cam.Top, cam.Width, cam.Height));
        PutValue(values, name + "ShaderID", cam.ShaderID);
        PutValue(values, name + "ShaderHandle", cam.ShaderHandle);
        PutValue(values, name + "Rotation", cam.Rotation);
        PutValue(values, name + "Pivot", cam.Pivot);
        PutValue(values, name + "PivotOffset", cam.PivotOffset);
    }
    for (size_t i = 0; i < r_data.Viewports.size(); ++i)
    {
        const RestoredData::ViewportData &view = r_data.Viewports[i];
        const std::string name = prefix + "Viewports[" + std::to_string(i) + "].";
        PutValue(values, name + "ID", view.ID);
        PutValue(values, name + "Flags", view.Flags);
        PutValue(values, name + "Rect", RectWH(view.Left, view.Top, view.Width, view.Height));
        PutValue(values, name + "ZOrder", view.ZOrder);
        PutValue(values, name + "CamID", view.CamID);
        PutValue(values, name + "ShaderID", view.ShaderID);
        PutValue(values, name + "ShaderHandle", view.ShaderHandle);
    }
    for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
    {
        const RestoredData::ChannelInfo &chan = r_data.AudioChans[i];
        const std::string name = prefix + "AudioChans[" + std::to_string(i) + "].";
        PutValue(values, name + "ClipID", chan.ClipID);
        PutValue(values, name + "FileName", chan.FileName);
        PutValue(values, name + "BundlingType", chan.BundlingType);
        PutValue(values, name + "AudioType", chan.AudioType);
        PutValue(values, name + "Flags", chan.Flags);
        PutValue(values, name + "Pos", chan.Pos);
        PutValue(values, name + "Priority", chan.Priority);
        PutValue(values, name + "Repeat", chan.Repeat);
        PutValue(values, name + "Vol", chan.Vol);
        PutValue(values, name + "VolAsPercent", chan.VolAsPercent);
        PutValue(values, name + "Pan", chan.Pan);
        PutValue(values, name + "Speed", chan.Speed);
        PutValue(values, name + "Source", Point(chan.XSource, chan.YSource));
        PutValue(values, name + "MaxDist", chan.MaxDist);
    }
    for (size_t i = 0; i < r_data.DynamicSurfaces.size(); ++i)
    {
        if (r_data.DynamicSurfaces[i])
            values[prefix + "DynamicSurfaces[" + std::to_string(i) + "]"] = BitmapText(r_data.DynamicSurfaces[i].get());
    }
    PutValue(values, prefix + "Room", r_data.Room);
    for (size_t i = 0; i < r_data.RoomBkgScene.size(); ++i)
        values[prefix + "RoomBkgScene[" + std::to_string(i) + "]"] = BitmapText(r_data.RoomBkgScene[i].get());
    for (int i = 0; i < kNumRoomAreaTypes; ++i)
    {
        if (r_data.RoomMask[i])
            values[prefix + "RoomMask[" + std::to_string(i) + "]"] = BitmapText(r_data.RoomMask[i].get());
    }
    PutValue(values, prefix + "RoomLightLevels", r_data.RoomLightLevels);
    PutValue(values, prefix + "RoomTintLevels", r_data.RoomTintLevels);
    PutValue(values, prefix + "RoomZoomLevels1", r_data.RoomZoomLevels1);
    PutValue(values, prefix + "RoomZoomLevels2", r_data.RoomZoomLevels2);
    PutValue(values, prefix + "HasPluginData", r_data.HasPluginData);
    PutValue(values, prefix + "PluginData", r_data.PluginData);
    const SaveRestoredDataCounts &counts = r_data.DataCounts;
    PutValue(values, prefix + "DataCounts.GameInfo", counts.GameInfo);
    PutValue(values, prefix + "DataCounts.AudioClipTypes", counts.AudioClipTypes);
    PutValue(values, prefix + "DataCounts.Characters", counts.Characters);
    PutValue(values, prefix + "DataCounts.Dialogs", counts.Dialogs);
    PutValue(values, prefix + "DataCounts.DialogOptions", counts.DialogOptions);
    PutValue(values, prefix + "DataCounts.GUIs", counts.GUIs);
    PutValue(values, prefix + "DataCounts.GUIControls", counts.GUIControls);
    PutValue(values, prefix + "DataCounts.InventoryItems", counts.InventoryItems);
    PutValue(values, prefix + "DataCounts.Cursors", counts.Cursors);
    PutValue(values, prefix + "DataCounts.Views", counts.Views);
    PutValue(values, prefix + "DataCounts.ViewLoops", counts.ViewLoops);
    PutValue(values, prefix + "DataCounts.ViewFrames", counts.ViewFrames);
    PutValue(values, prefix + "DataCounts.Room", counts.Room);
}

// The values of a game that the blocks hold outside the field tables: the game setup's options and values, the
// palette, the interface's and the cursor's values, the viewports and cameras, the room's play values that the "Game
// State" block holds, the overlays and the move lists (by their tables), the dynamic sprites, and what the reader keeps
// aside
SaveValues GameSaveValues(Game &game, const RestoredData &r_data)
{
    SaveValues values;
    for (int opt = 0; opt < GameDef::MAX_OPTIONS; ++opt)
        PutValue(values, "Options[" + std::to_string(opt) + "]", game.Options[opt]);
    PutValue(values, "PlayerCharacterID", game.PlayerCharacterID);
    PutValue(values, "DialogBulletSprite", game.DialogBulletSprite);
    PutValue(values, "InventoryCursorHotspotColor", game.InventoryCursorHotspotColor);
    PutValue(values, "InventoryCursorHotspotCrossColor", game.InventoryCursorHotspotCrossColor);
    PutValue(values, "InventoryCursorHotspotSprite", game.InventoryCursorHotspotSprite);
    PutValue(values, "DefaultLipSyncFrame", game.DefaultLipSyncFrame);
    for (int i = 0; i < 256; ++i)
    {
        const RGB &rgb = game.Palette[i];
        values["Palette[" + std::to_string(i) + "]"] =
            std::to_string(rgb.r) + "," + std::to_string(rgb.g) + "," + std::to_string(rgb.b);
    }
    PutValue(values, "IfacePopped", game.IfacePopped);
    PutValue(values, "Paused", game.Paused);
    PutValue(values, "MouseOnIface", game.MouseOnIface);
    PutValue(values, "Viewports.AutoRoomViewport", game.Viewports.IsAutoRoomViewport());
    PutValue(values, "Viewports.RoomCameraCount", game.Viewports.GetRoomCameraCount());
    PutValue(values, "Viewports.RoomViewportCount", game.Viewports.GetRoomViewportCount());
    const Room &room = game.GetRoom();
    PutValue(values, "Room.LoadedWidth", room.LoadedWidth);
    PutValue(values, "Room.LoadedHeight", room.LoadedHeight);
    PutValue(values, "Room.ScriptFinished", room.ScriptFinished);
    PutValue(values, "Room.AnimBackgroundDelay", room.AnimBackgroundDelay);
    PutValue(values, "Room.BgFrame", room.BgFrame);
    PutValue(values, "Room.BgFrameLocked", room.BgFrameLocked);
    PutValue(values, "Room.WalkableAreasOn", room.WalkableAreasOn);
    PutValue(values, "Room.EnteredAt", Point(room.EnteredAtX, room.EnteredAtY));
    PutValue(values, "Room.EnteredEdge", room.EnteredEdge);
    PutScreenValues(values, game);
    PutRestoredDataValues(values, r_data);
    return values;
}

// A line "<name>: <restored> != <started>" for each value in which the two differ; a value that one of them does not
// have is "(none)" there
void AddValueLines(std::vector<std::string> &lines, const SaveValues &restored, const SaveValues &started)
{
    for (const auto &value : restored)
    {
        const auto in_started = started.find(value.first);
        const std::string was = in_started == started.end() ? "(none)" : in_started->second;
        if (value.second != was)
            lines.push_back(value.first + ": " + value.second + " != " + was);
    }
    for (const auto &value : started)
    {
        if (restored.find(value.first) == restored.end())
            lines.push_back(value.first + ": (none) != " + value.second);
    }
}

// The lines of DiffFields by the table of T, without the derived fields, for each element of a restored list, against
// the started list's element or, past its end, a new one: "<name>[<index>].<field>: <restored> != <started>"; and a
// line if the lengths differ
template <typename T, typename List>
void AddListLines(std::vector<std::string> &lines, const std::string &name, const List &restored, const List &started)
{
    using Element = std::remove_cv_t<std::remove_reference_t<decltype(*std::begin(restored))>>;
    const Element none{};
    const size_t count = std::size(restored);
    if (count != std::size(started))
        lines.push_back(name + ": " + std::to_string(count) + " items != " + std::to_string(std::size(started)) +
                        " items");
    for (size_t i = 0; i < count; ++i)
    {
        const Element &other = i < std::size(started) ? started[i] : none;
        for (const String &line : DiffFields<T>(restored[i], other, false))
            lines.push_back(name + "[" + std::to_string(i) + "]." + line.GetCStr());
    }
}

// The record types of a class of the "GUI" block, as savegame_blocks.cpp states them for its lists (GUIRecords and the
// others): a test reaches a GUI object's records through Record<R>(), as they are its protected bases
template <typename... Records>
struct GuiParts
{
    // The record types' names, as a save's schema has them
    static std::vector<std::string> Names() { return {Records::Fields().Name...}; }

    // Changes every saved field of the object (AlterFields of each record)
    template <typename Object>
    static void Alter(Object &object)
    {
        (AlterFields(object.template MutableRecord<Records>()), ...);
    }

    // Adds a line "<prefix><field>: <a> != <b>" for each field in which two objects differ, by each record's table
    // (DiffFields), without the derived fields
    template <typename Object>
    static void AddLines(std::vector<std::string> &lines, const std::string &prefix, const Object &a, const Object &b)
    {
        const auto add = [&](const std::vector<String> &diff)
        {
            for (const String &line : diff)
                lines.push_back(prefix + line.GetCStr());
        };
        (add(DiffFields<Records>(a.template Record<Records>(), b.template Record<Records>(), false)), ...);
    }
};

using GuiMainParts = GuiParts<GUIObjectDef, GUIObjectState, GUIDef, GUIState>;
using GuiButtonParts = GuiParts<GUIObjectDef, GUIObjectState, GUIControlDef, GUIControlState, GUITextStyleDef,
                                GUITextStyleState, GUITextDef, GUIButtonDef, GUIButtonState>;
using GuiLabelParts = GuiParts<GUIObjectDef, GUIObjectState, GUIControlDef, GUIControlState, GUITextStyleDef,
                               GUITextStyleState, GUITextDef, GUILabelState>;
using GuiInvWindowParts =
    GuiParts<GUIObjectDef, GUIObjectState, GUIControlDef, GUIControlState, GUIInvWindowDef, GUIInvWindowState>;
using GuiSliderParts =
    GuiParts<GUIObjectDef, GUIObjectState, GUIControlDef, GUIControlState, GUISliderDef, GUISliderState>;
using GuiTextBoxParts = GuiParts<GUIObjectDef, GUIObjectState, GUIControlDef, GUIControlState, GUITextStyleDef,
                                 GUITextStyleState, GUITextDef, GUITextBoxDef>;
using GuiListBoxParts = GuiParts<GUIObjectDef, GUIObjectState, GUIControlDef, GUIControlState, GUITextStyleDef,
                                 GUITextStyleState, GUIListBoxDef, GUIListBoxState>;

// The lines in which two lists of GUIs or controls differ, record by record (GuiParts::AddLines): "<name>[<index>].<field>"
template <typename Parts, typename Object>
void AddGuiListLines(std::vector<std::string> &lines, const std::string &name, const std::vector<Object> &restored,
                     const std::vector<Object> &started)
{
    if (restored.size() != started.size())
        lines.push_back(name + ": " + std::to_string(restored.size()) + " items != " + std::to_string(started.size()) +
                        " items");
    for (size_t i = 0; i < std::min(restored.size(), started.size()); ++i)
        Parts::AddLines(lines, name + "[" + std::to_string(i) + "].", restored[i], started[i]);
}

// The lines in which the GUIs, their controls and the button animations of two games differ
void AddGuiLines(std::vector<std::string> &lines, const Game &restored, const Game &started)
{
    AddGuiListLines<GuiMainParts>(lines, "Guis", restored.Guis, started.Guis);
    AddGuiListLines<GuiButtonParts>(lines, "GuiButtons", restored.GuiButtons, started.GuiButtons);
    AddGuiListLines<GuiLabelParts>(lines, "GuiLabels", restored.GuiLabels, started.GuiLabels);
    AddGuiListLines<GuiInvWindowParts>(lines, "GuiInvWindows", restored.GuiInvWindows, started.GuiInvWindows);
    AddGuiListLines<GuiSliderParts>(lines, "GuiSliders", restored.GuiSliders, started.GuiSliders);
    AddGuiListLines<GuiTextBoxParts>(lines, "GuiTextBoxes", restored.GuiTextBoxes, started.GuiTextBoxes);
    AddGuiListLines<GuiListBoxParts>(lines, "GuiListBoxes", restored.GuiListBoxes, started.GuiListBoxes);
    AddListLines<AnimatingGUIButton>(lines, "ButtonAnimations", restored.ButtonAnimations, started.ButtonAnimations);
}

// The redraw flags of every GUI and control cleared (Transient: a restore sets them on what it reads)
void ClearGuiRedrawFlags(Game &game)
{
    for (GUIMain &gui : game.Guis)
        gui.ClearChanged();
    const auto clear = [](auto &controls)
    {
        for (GUIControl &control : controls)
            control.ClearChanged();
    };
    clear(game.GuiButtons);
    clear(game.GuiLabels);
    clear(game.GuiInvWindows);
    clear(game.GuiSliders);
    clear(game.GuiTextBoxes);
    clear(game.GuiListBoxes);
}

// Changes every saved field of every GUI and control of the game (GuiParts::Alter), then gives the fields that index
// something values that the reader keeps (a value out of range would get a new game's: FinishRestoredGuiObject in
// savegame_blocks.cpp): a list box three items, its top item the last, one visible row; the controls a rotation with a
// fraction; and the game one button animation, every field changed, on the second GUI's button and a frame of the framed
// view
void AlterGuis(Game &game)
{
    for (GUIMain &gui : game.Guis)
        GuiMainParts::Alter(gui);
    for (GUIButton &button : game.GuiButtons)
        GuiButtonParts::Alter(button);
    for (GUILabel &label : game.GuiLabels)
        GuiLabelParts::Alter(label);
    for (GUIInvWindow &inv : game.GuiInvWindows)
        GuiInvWindowParts::Alter(inv);
    for (GUISlider &slider : game.GuiSliders)
        GuiSliderParts::Alter(slider);
    for (GUITextBox &box : game.GuiTextBoxes)
        GuiTextBoxParts::Alter(box);
    for (GUIListBox &box : game.GuiListBoxes)
    {
        GuiListBoxParts::Alter(box);
        GUIListBoxDef &def = box.MutableRecord<GUIListBoxDef>();
        def.Items = {"first", "second", "third"};
        GUIListBoxState &state = box.MutableRecord<GUIListBoxState>();
        state.SavedGameIndex = {4, 5, 6};
        state.SelectedItem = 1;
        state.TopItem = 2;
        const GUIControlDef &frame = box.Record<GUIControlDef>();
        box.MutableRecord<GUIObjectDef>().Height = 2 * (frame.BorderWidth + frame.PaddingY) + 2;
    }
    const auto turn = [](auto &controls)
    {
        for (GUIControl &control : controls)
            control.MutableRecord<GUIObjectState>().Rotation = 12.5f;
    };
    turn(game.GuiButtons);
    turn(game.GuiLabels);
    turn(game.GuiInvWindows);
    turn(game.GuiSliders);
    turn(game.GuiTextBoxes);
    turn(game.GuiListBoxes);
    AnimatingGUIButton anim;
    AlterFields(anim);
    anim.GuiID = 1;
    anim.ControlID = 0; // the GUI's first control, a button (MakeGuis)
    anim.ButtonID = 1;
    anim.View = kFramedView;
    anim.Loop = 1;
    anim.Frame = 1;
    game.ButtonAnimations.push_back(anim);
}

// The lines in which a restored room state differs from a started one, by its table: the objects element by element,
// against a new object past the end of the started list (AddListLines; DiffFields gives one line for lists whose
// lengths differ), every other field by DiffFields; the derived fields are left out
void AddRoomStateLines(std::vector<std::string> &lines, const std::string &prefix, const RoomState &restored,
                       const RoomState &started)
{
    AddListLines<RoomObject>(lines, prefix + "Objects", restored.Objects, started.Objects);
    for (const String &line : DiffFields(restored, started, false))
        lines.push_back(prefix + line.GetCStr());
}

// The fields in which a game that a save was read into differs from a game started as it was, one line each, in the
// form of DiffFields with the field's place in front, the restored value first ("Characters[1].Baseline: 9 != 8"): the
// game state, the characters, inventory items, dialogs, mouse cursors, views and audio types by their tables, the GUIs,
// their controls and the button animations by their records' tables (AddGuiLines), without their derived fields; the
// room states (none for a room that the started game has no state for) and the temporary room's; the values that no
// table holds (GameSaveValues), with what each reader kept aside
std::vector<std::string> ChangedFields(Game &restored, const RestoredData &r_data, Game &started,
                                       const RestoredData &started_data)
{
    std::vector<std::string> lines;
    for (const String &line : DiffFields(restored.Play, started.Play, false))
        lines.push_back(std::string("Play.") + line.GetCStr());
    AddListLines<CharacterDef>(lines, "Characters", restored.Characters, started.Characters);
    AddListLines<CharacterState>(lines, "Characters", restored.Characters, started.Characters);
    AddListLines<InventoryItemDef>(lines, "InventoryItems", restored.InventoryItems, started.InventoryItems);
    AddListLines<InventoryItemState>(lines, "InventoryItems", restored.InventoryItems, started.InventoryItems);
    AddListLines<DialogDef>(lines, "Dialogs", restored.Dialogs, started.Dialogs);
    AddListLines<DialogState>(lines, "Dialogs", restored.Dialogs, started.Dialogs);
    AddListLines<MouseCursorDef>(lines, "MouseCursors", restored.MouseCursors, started.MouseCursors);
    AddListLines<ViewDef>(lines, "Views", restored.Views, started.Views);
    AddListLines<AudioClipTypeDef>(lines, "AudioClipTypes", restored.AudioClipTypes, started.AudioClipTypes);
    AddGuiLines(lines, restored, started);
    const RoomState none{};
    for (int i = 0; i < MAX_ROOMS; ++i)
    {
        const RoomState *in_restored = restored.RoomStates[i].get();
        const RoomState *in_started = started.RoomStates[i].get();
        if (in_restored || in_started)
            AddRoomStateLines(lines, "RoomStates[" + std::to_string(i) + "].", in_restored ? *in_restored : none,
                              in_started ? *in_started : none);
    }
    AddRoomStateLines(lines, "TempState.", restored.GetRoom().TempState, started.GetRoom().TempState);
    AddValueLines(lines, GameSaveValues(restored, r_data), GameSaveValues(started, started_data));
    // a list of two parts gives its length line once
    std::vector<std::string> unique;
    std::set<std::string> seen;
    for (std::string &line : lines)
    {
        if (seen.insert(line).second)
            unique.push_back(std::move(line));
    }
    return unique;
}

} // namespace

//-----------------------------------------------------------------------------
//
// A save holds the objects of the entity lists that differ from a new game's (PLAN.md 5.12 step 2): the writer compares
// each object with that of a baseline, a game started as a restore starts the game it reads a save into
// (StartSaveBaseline), and leaves out the equal ones, whole objects only
//
//-----------------------------------------------------------------------------

namespace
{

// The blocks that hold an entity list, with the list's length in the fixture's game and the record types of an object
const struct EntityListBlock
{
    const char *Name;
    size_t Length;
    std::vector<std::string> Types;
} kEntityListBlocks[] = {
    {"Audio", kAudioTypeCount, {"AudioClipTypeDef"}},
    {"Characters", kCharacterCount, {"CharacterDef", "CharacterState"}},
    {"Dialogs", kDialogCount, {"DialogDef", "DialogState"}},
    {"Inventory Items", kItemCount, {"InventoryItemDef", "InventoryItemState"}},
    {"Mouse Cursors", kCursorCount, {"MouseCursorDef"}},
    {"Views", kViewCount, {"ViewDef"}},
};

const SaveCmpSelection kEntityListSelection = static_cast<SaveCmpSelection>(
    kSaveCmp_Audio | kSaveCmp_Characters | kSaveCmp_Dialogs | kSaveCmp_InvItems | kSaveCmp_Cursors | kSaveCmp_Views);

// The blocks whose entity list holds the script name of each of its objects (savegame_blocks.cpp, since
// kSaveRev_ListNames), which are named as their lists are in the restore's messages
bool HoldsListNames(const std::string &block)
{
    return block == "Characters" || block == "Inventory Items" || block == "Dialogs" || block == "Mouse Cursors";
}

// Reads what an entity list of a block holds before its schema: the list's length, the views' loop and frame counts or
// the dialogs' option counts, the script names of the four lists of HoldsListNames (into names, if given). Returns the
// length; the reader is left at the schema, the names' place between names_at and that.
int64_t ReadSavedListHead(RecordInput &rec, const std::string &block, std::vector<std::string> *names, size_t &names_at)
{
    const int64_t length = rec.ReadInt();
    for (int64_t i = 0; i < length && rec.Ok() && (block == "Views" || block == "Dialogs"); ++i)
    {
        const int64_t count = rec.ReadInt(); // a view's loops, a dialog's options
        for (int64_t loop = 0; loop < count && rec.Ok() && block == "Views"; ++loop)
            rec.ReadInt(); // a loop's frames
    }
    names_at = rec.GetPosition();
    for (int64_t i = 0; i < length && rec.Ok() && HoldsListNames(block); ++i)
    {
        const String name = rec.ReadString();
        if (names)
            names->emplace_back(name.GetCStr());
    }
    return length;
}

// Reads a record set as a block holds it, by the schema read: the names of its records' types, in its order; reads past
// the records. Fails the read on a type that the schema does not have.
std::vector<std::string> ReadSavedRecordSet(RecordInput &rec)
{
    std::vector<std::string> types;
    const RecordSchema &schema = rec.GetSchema();
    const uint64_t records = rec.ReadCount();
    for (uint64_t r = 0; r < records && rec.Ok(); ++r)
    {
        const int64_t type = rec.ReadInt();
        if (type < 0 || static_cast<uint64_t>(type) >= schema.GetCount())
        {
            rec.Fail("a record of a type that the schema does not have");
            break;
        }
        types.emplace_back(schema.GetType(static_cast<size_t>(type)).Name.GetCStr());
        rec.Skip(ValueShape::RecordOf(schema.GetType(static_cast<size_t>(type)).Name));
    }
    return types;
}

// Reads the objects of an entity list after its schema: the count of the objects written, each object's index and
// record set (ReadSavedRecordSet), by its index
std::map<size_t, std::vector<std::string>> ReadSavedObjects(RecordInput &rec)
{
    std::map<size_t, std::vector<std::string>> objects;
    const uint64_t count = rec.ReadCount();
    for (uint64_t i = 0; i < count && rec.Ok(); ++i)
    {
        const int64_t index = rec.ReadInt();
        objects[static_cast<size_t>(index)] = ReadSavedRecordSet(rec);
    }
    return objects;
}

// The objects that a block's entity list holds (savegame_blocks.cpp), read by the block's own schema: for each object
// written, by its index, the names of its records' types in the order of its record set; and the list's script names
// into names, if given. ok is false if the save has no such block or the list cannot be read. The layout: the list's
// head (ReadSavedListHead), the schema, the count of the objects, each object's index and record set.
std::map<size_t, std::vector<std::string>> SavedListObjects(const std::vector<uint8_t> &save, const std::string &block,
                                                            bool &ok, std::vector<std::string> *names = nullptr)
{
    ok = false;
    const std::vector<uint8_t> data = BlockData(save, block);
    if (data.empty())
        return {};
    RecordInput rec(data);
    size_t names_at = 0;
    ReadSavedListHead(rec, block, names, names_at);
    if (!rec.Ok() || !rec.ReadSchema())
        return {};
    std::map<size_t, std::vector<std::string>> objects = ReadSavedObjects(rec);
    ok = rec.Ok();
    return objects;
}

// The "GUI" block of a save (savegame_blocks.cpp), read as its layout has it: the seven lists' heads (each list's length,
// the GUIs' control counts, the script names), the schema, each list's objects (ReadSavedObjects), the button animations'
// record sets. Ok is false if the save has no such block or it cannot be read to its end.
struct SavedGuiBlock
{
    static constexpr size_t kListCount = 7; // GUIs, buttons, labels, inventory windows, sliders, text boxes, list boxes
    std::vector<int64_t> Lengths;
    std::vector<int64_t> ControlCounts;
    std::vector<std::vector<std::string>> Names;
    std::vector<std::string> TypeNames; // of the schema
    std::vector<std::map<size_t, std::vector<std::string>>> Objects;
    std::vector<std::vector<std::string>> Animations;
    bool Ok = false;
};

SavedGuiBlock ReadSavedGuiBlock(const std::vector<uint8_t> &save)
{
    SavedGuiBlock block;
    const std::vector<uint8_t> data = BlockData(save, "GUI");
    if (data.empty())
        return block;
    RecordInput rec(data);
    for (size_t list = 0; list < SavedGuiBlock::kListCount && rec.Ok(); ++list)
    {
        const int64_t length = rec.ReadInt();
        block.Lengths.push_back(length);
        for (int64_t i = 0; list == 0 && i < length && rec.Ok(); ++i)
            block.ControlCounts.push_back(rec.ReadInt());
        block.Names.emplace_back();
        for (int64_t i = 0; i < length && rec.Ok(); ++i)
            block.Names.back().emplace_back(rec.ReadString().GetCStr());
    }
    if (!rec.Ok() || !rec.ReadSchema())
        return block;
    for (size_t i = 0; i < rec.GetSchema().GetCount(); ++i)
        block.TypeNames.emplace_back(rec.GetSchema().GetType(i).Name.GetCStr());
    for (size_t list = 0; list < SavedGuiBlock::kListCount && rec.Ok(); ++list)
        block.Objects.push_back(ReadSavedObjects(rec));
    const uint64_t animations = rec.ReadCount();
    for (uint64_t i = 0; i < animations && rec.Ok(); ++i)
        block.Animations.push_back(ReadSavedRecordSet(rec));
    block.Ok = rec.Ok() && rec.Remaining() == 0;
    return block;
}

// The objects of SavedListObjects as text: "<index>: <type> <type>", one line each
std::string ObjectLines(const std::map<size_t, std::vector<std::string>> &objects)
{
    std::string text;
    for (const auto &object : objects)
    {
        text += std::to_string(object.first) + ":";
        for (const std::string &type : object.second)
            text += " " + type;
        text += "\n";
    }
    return text;
}

// The line that ObjectLines gives for one object of a block of kEntityListBlocks
std::string ObjectLine(const char *block, size_t index)
{
    for (const EntityListBlock &list : kEntityListBlocks)
    {
        if (std::string(list.Name) == block)
            return ObjectLines({{index, list.Types}});
    }
    return "(no such block)";
}

// The fields in which the entity lists of two games differ by the tables of their objects' records, without the derived
// fields (a restore computes them again), a line each
std::string DiffEntityLists(const Game &a, const Game &b)
{
    std::string out;
    DiffElements<CharacterDef>("character", a.Characters, b.Characters, false, out);
    DiffElements<CharacterState>("character", a.Characters, b.Characters, false, out);
    DiffElements<InventoryItemDef>("item", a.InventoryItems, b.InventoryItems, false, out);
    DiffElements<InventoryItemState>("item", a.InventoryItems, b.InventoryItems, false, out);
    DiffElements<DialogDef>("dialog", a.Dialogs, b.Dialogs, false, out);
    DiffElements<DialogState>("dialog", a.Dialogs, b.Dialogs, false, out);
    DiffElements<MouseCursorDef>("cursor", a.MouseCursors, b.MouseCursors, false, out);
    DiffElements<ViewDef>("view", a.Views, b.Views, false, out);
    DiffElements<AudioClipTypeDef>("audio type", a.AudioClipTypes, b.AudioClipTypes, false, out);
    return out;
}

std::string JoinLines(const std::vector<String> &lines)
{
    std::string text;
    for (const String &line : lines)
        text += std::string(line.GetCStr()) + "\n";
    return text;
}

// Tells whether the error, or one that caused it, has this code (a block's error is wrapped in the list's)
bool HasErrorCode(const HSaveError &err, SavegameErrorType code)
{
    if (err->Code() == code)
        return true;
    for (PError cause = err->PreviousError(); cause; cause = cause->PreviousError())
    {
        if (cause->Code() == code)
            return true;
    }
    return false;
}

} // namespace

// Fixture for the saves written against a baseline: the game of GameEntities started as a new game is
class SaveAgainstBaseline : public GameEntities
{
protected:
    void SetUp() override
    {
        GameEntities::SetUp();
        StartForRestore();
    }

    // Saves the blocks of cmp from the current game against a baseline started for it, as SaveGameState does
    static void SaveAgainstNewBaseline(SaveCmpSelection cmp, std::vector<uint8_t> &saved)
    {
        std::unique_ptr<Game> baseline = StartBaseline();
        ASSERT_NE(nullptr, baseline);
        std::string error;
        const bool ok = SaveAgainst(baseline.get(), cmp, saved, error);
        EndGame(*baseline);
        ASSERT_TRUE(ok) << error;
    }

    // For each saved row of Record's table: the row's field alone changed in element at of a list of the running game
    // (AlterField), the block saved against the baseline. A line per row whose save does not hold that element alone
    // with every record type of the block's objects, or whose change the comparison does not see (SavedFieldsEqual).
    template <typename Record, typename Object>
    static std::string RowsNotSavedAlone(const Game &baseline, std::vector<Object> &list, size_t at, const char *block,
                                         SaveCmpSelection cmp)
    {
        std::string out;
        for (const FieldRow<Record> &row : Record::Fields())
        {
            if (row.Role != FieldRole::Saved || !row.Ops)
                continue;
            const Object was = list[at];
            AlterField<Record>(list[at], row);
            std::vector<uint8_t> saved;
            std::string error;
            if (SavedFieldsEqual<Record>(was, list[at]))
            {
                out += std::string(row.Name) + ": the change is not seen\n";
            }
            else if (!SaveAgainst(&baseline, cmp, saved, error))
            {
                out += std::string(row.Name) + ": " + error + "\n";
            }
            else
            {
                bool ok = false;
                const std::string objects = ObjectLines(SavedListObjects(saved, block, ok));
                if (!ok || objects != ObjectLine(block, at))
                    out += std::string(row.Name) + ": the save holds\n" + objects;
            }
            list[at] = was;
        }
        return out;
    }

    // Gives the definition's GUIs and controls script names of their own (MakeDefinition gives them none): "gPanel<g>",
    // and "c<type>_<g>" for GUI g's control of a type; the caller starts the game again (StartForRestore)
    static void GiveEveryGuiAScriptName(GameDef &def)
    {
        for (int g = 0; g < kGuiCount; ++g)
        {
            def.Guis[g].SetName(String::FromFormat("gPanel%d", g));
            for (GUIControlType type : kControlTypes)
                ControlOf(def, type, g)->SetName(String::FromFormat("c%d_%d", static_cast<int>(type), g));
        }
    }

    // The script names of a list of the "GUI" block in the definition: list 0 the GUIs, then the controls of each type of
    // kControlTypes, whose order is the block's
    static std::vector<std::string> GuiNames(const GameDef &def, size_t list)
    {
        std::vector<std::string> names;
        for (int g = 0; g < kGuiCount; ++g)
            names.emplace_back(
                (list == 0 ? def.Guis[g].GetName() : ControlOf(def, kControlTypes[list - 1], g)->GetName()).GetCStr());
        return names;
    }

    // Gives the definition's inventory items and mouse cursors script names of their own (MakeDefinition gives the
    // characters and the dialogs theirs), so that every object of the four lists whose names a save holds has one; the
    // caller starts the game again (StartForRestore)
    static void GiveEveryObjectAScriptName(GameDef &def)
    {
        def.InventoryItemScriptNames.clear();
        for (int i = 0; i < kItemCount; ++i)
            def.InventoryItemScriptNames.push_back(String::FromFormat("iThing%d", i));
        for (int i = 0; i < kCursorCount; ++i)
            def.MouseCursors[i].ScriptName = String::FromFormat("mode%d", i);
    }

    // An entity list whose script names a save holds: its block, which is also its name in the restore's messages, the
    // block's selection, the list's length, and the script name of object i in a definition
    struct NamedList
    {
        std::string Block;
        SaveCmpSelection Selection;
        size_t Length;
        std::function<String &(GameDef &, size_t)> ScriptName;
    };

    static std::vector<NamedList> NamedLists()
    {
        return {
            {"Characters", kSaveCmp_Characters, kCharacterCount,
             [](GameDef &def, size_t i) -> String & { return def.Characters[i].ScriptName; }},
            {"Inventory Items", kSaveCmp_InvItems, kItemCount,
             [](GameDef &def, size_t i) -> String & { return def.InventoryItemScriptNames[i]; }},
            {"Dialogs", kSaveCmp_Dialogs, kDialogCount,
             [](GameDef &def, size_t i) -> String & { return def.Dialogs[i].ScriptName; }},
            {"Mouse Cursors", kSaveCmp_Cursors, kCursorCount,
             [](GameDef &def, size_t i) -> String & { return def.MouseCursors[i].ScriptName; }},
        };
    }

    // The message of a restore refused for a script name that differs between the save and the game
    static std::string NameMismatch(const std::string &block, size_t index, const String &in_save,
                                    const String &in_game)
    {
        return "Mismatching " + block + ": #" + std::to_string(index) + " is \"" + in_save.GetCStr() +
               "\" in the save and \"" + in_game.GetCStr() + "\" in the game.";
    }

    // Restores the save into the running game as the engine does (RestoreGameState), or prescans it (PrescanSaveState),
    // and expects the refusal of a save that does not fit the game: the error kSvgErr_GameContentAssertion with that
    // message, and the running game as it was. The caller gives the game a global script (EmptyScripts). A restore's new
    // game clips the GUIs' controls and needs the GUI's color depth, as StartWholeGame; both are put back.
    static void ExpectRefusedAsNotFittingTheGame(const std::vector<uint8_t> &saved, SaveCmpSelection cmp,
                                                 const std::string &message, bool prescan)
    {
        Game &game = Game::Current();
        const std::string before = ContentLines(game);
        const bool clip_controls = GUI::Options.ClipControls;
        const int gui_color_depth = GUI::Context.GameColorDepth;
        GUI::Options.ClipControls = true;
        GUI::Context.GameColorDepth = 32;
        Stream in(std::make_unique<VectorStream>(saved));
        SavegameDescription desc;
        HSaveError err = prescan ? PrescanSaveState(&in, SaveDataFormat(), desc, cmp)
                                 : RestoreGameState(&in, SaveDataFormat(), desc, cmp);
        GUI::Context.GameColorDepth = gui_color_depth;
        GUI::Options.ClipControls = clip_controls;
        ASSERT_FALSE(err);
        EXPECT_TRUE(HasErrorCode(err, kSvgErr_GameContentAssertion)) << err->FullMessage().GetCStr();
        EXPECT_NE(std::string::npos, std::string(err->FullMessage().GetCStr()).find(message))
            << err->FullMessage().GetCStr();
        EXPECT_EQ(&game, &Game::Current());
        EXPECT_EQ(before, ContentLines(game));
    }
};

// Without a baseline every object of every entity list is written, each with every record type of its list
TEST_F(SaveAgainstBaseline, SaveWithoutABaselineHoldsEveryObject)
{
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kEntityListSelection, saved, error)) << error;
    for (const EntityListBlock &list : kEntityListBlocks)
    {
        SCOPED_TRACE(list.Name);
        bool ok = false;
        const auto objects = SavedListObjects(saved, list.Name, ok);
        ASSERT_TRUE(ok);
        std::map<size_t, std::vector<std::string>> every;
        for (size_t i = 0; i < list.Length; ++i)
            every[i] = list.Types;
        EXPECT_EQ(ObjectLines(every), ObjectLines(objects));
    }
}

// A game equal to its baseline (a new game) gives a save whose entity lists hold no object; read into a new game, the
// save gives the objects of the game that wrote it
TEST_F(SaveAgainstBaseline, NewGameSavesNoObject)
{
    Game &game = Game::Current();
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kEntityListSelection, saved);
    for (const EntityListBlock &list : kEntityListBlocks)
    {
        SCOPED_TRACE(list.Name);
        bool ok = false;
        EXPECT_EQ("", ObjectLines(SavedListObjects(saved, list.Name, ok)));
        EXPECT_TRUE(ok);
    }

    EmptyScripts scripts(game);
    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    RestoredData r_data;
    HSaveError err = ReadIntoNewGame(saved, kEntityListSelection, r_data, *incoming);
    EXPECT_TRUE(err) << err->FullMessage().GetCStr();
    EXPECT_EQ("", DiffEntityLists(game, *incoming));
    EndGame(*incoming);
}

// An object changed in one of its records is the one object of its list that the save holds, with all its records:
// a character once in its definition's record and once in its state's, and one object of every other list (a view by
// a field of one of its frames)
TEST_F(SaveAgainstBaseline, ObjectChangedInOneRecordIsTheOneSaved)
{
    Game &game = Game::Current();
    const struct
    {
        const char *Block;
        size_t Index;
        std::function<void(Game &)> Change;
    } cases[] = {
        {"Characters", 1, [](Game &g) { AlterFields<CharacterDef>(g.Characters[1]); }},
        {"Characters", 2, [](Game &g) { AlterFields<CharacterState>(g.Characters[2]); }},
        {"Inventory Items", 2, [](Game &g) { AlterFields<InventoryItemDef>(g.InventoryItems[2]); }},
        {"Dialogs", 1, [](Game &g) { AlterFields(g.Dialogs[1].Options[2]); }},
        {"Mouse Cursors", kLookCursor, [](Game &g) { AlterFields(g.MouseCursors[kLookCursor]); }},
        {"Views", kFramedView, [](Game &g) { AlterFields(g.Views[kFramedView].Loops[1].Frames[0]); }},
        {"Audio", 2, [](Game &g) { AlterFields(g.AudioClipTypes[2]); }},
    };
    for (const auto &c : cases)
    {
        SCOPED_TRACE(testing::Message() << c.Block << " " << c.Index);
        StartForRestore();
        c.Change(game);
        std::vector<uint8_t> saved;
        SaveAgainstNewBaseline(kEntityListSelection, saved);
        for (const EntityListBlock &list : kEntityListBlocks)
        {
            bool ok = false;
            const std::string objects = ObjectLines(SavedListObjects(saved, list.Name, ok));
            EXPECT_TRUE(ok) << list.Name;
            EXPECT_EQ(std::string(list.Name) == c.Block ? ObjectLine(c.Block, c.Index) : std::string(), objects)
                << list.Name;
        }
    }
}

// The wiring of the comparison: every saved field of every record type of every entity list, changed alone in one
// object, puts that object in the save. A row whose member has rows of its own (the character state's bases, a dialog's
// options, a view's loops) is changed as a whole, every saved field in it (AlterField); ObjectChangedInOneRecordIsTheOneSaved
// changes a single frame of a loop.
TEST_F(SaveAgainstBaseline, EverySavedFieldChangedAlonePutsItsObjectInTheSave)
{
    Game &game = Game::Current();
    std::unique_ptr<Game> baseline = StartBaseline();
    ASSERT_NE(nullptr, baseline);
    EXPECT_EQ("", (RowsNotSavedAlone<CharacterDef>(*baseline, game.Characters, 1, "Characters", kSaveCmp_Characters)));
    EXPECT_EQ("",
              (RowsNotSavedAlone<CharacterState>(*baseline, game.Characters, 1, "Characters", kSaveCmp_Characters)));
    EXPECT_EQ("", (RowsNotSavedAlone<InventoryItemDef>(*baseline, game.InventoryItems, 1, "Inventory Items",
                                                       kSaveCmp_InvItems)));
    EXPECT_EQ("", (RowsNotSavedAlone<InventoryItemState>(*baseline, game.InventoryItems, 1, "Inventory Items",
                                                         kSaveCmp_InvItems)));
    EXPECT_EQ("", (RowsNotSavedAlone<DialogDef>(*baseline, game.Dialogs, 1, "Dialogs", kSaveCmp_Dialogs)));
    EXPECT_EQ("", (RowsNotSavedAlone<DialogState>(*baseline, game.Dialogs, 1, "Dialogs", kSaveCmp_Dialogs)));
    EXPECT_EQ("", (RowsNotSavedAlone<MouseCursorDef>(*baseline, game.MouseCursors, kLookCursor, "Mouse Cursors",
                                                     kSaveCmp_Cursors)));
    EXPECT_EQ("", (RowsNotSavedAlone<ViewDef>(*baseline, game.Views, kFramedView, "Views", kSaveCmp_Views)));
    EXPECT_EQ("", (RowsNotSavedAlone<AudioClipTypeDef>(*baseline, game.AudioClipTypes, 1, "Audio", kSaveCmp_Audio)));
    EndGame(*baseline);
}

// Several objects of every list changed (AlterFields), saved against a baseline and read into a new game on the same
// definition: every object, changed or not, is the saved game's; and the save written again from the restored game is
// the same bytes
TEST_F(SaveAgainstBaseline, ChangedAndUnchangedObjectsComeBackFromASave)
{
    Game &game = Game::Current();
    for (int i : {0, 2})
    {
        AlterParts<CharacterDef, CharacterState>(game.Characters[i], FieldRole::Saved);
        AlterParts<InventoryItemDef, InventoryItemState>(game.InventoryItems[i], FieldRole::Saved);
        AlterFields(game.AudioClipTypes[i]);
    }
    AlterParts<DialogDef, DialogState>(game.Dialogs[1], FieldRole::Saved);
    for (DialogOption &option : game.Dialogs[1].Options)
        option.Flags |= DFLG_TEXTSET; // a changed text is saved with its flag (EveryDialogOptionFieldIsRestored)
    AlterFields(game.MouseCursors[kPointerCursor]);
    AlterFields(game.MouseCursors[kBadViewCursor]);
    AlterFields(game.Views[kFramedView]);
    std::vector<uint8_t> first;
    SaveAgainstNewBaseline(kEntityListSelection, first);
    {
        bool ok = false;
        EXPECT_EQ("0: CharacterDef CharacterState\n2: CharacterDef CharacterState\n",
                  ObjectLines(SavedListObjects(first, "Characters", ok)));
        EXPECT_EQ("1: DialogDef DialogState\n", ObjectLines(SavedListObjects(first, "Dialogs", ok)));
    }

    {
        EmptyScripts scripts(game);
        std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
        RestoredData r_data;
        HSaveError err = ReadIntoNewGame(first, kEntityListSelection, r_data, *incoming);
        EXPECT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_EQ("", DiffEntityLists(game, *incoming));
        EndGame(*incoming);
    }

    HSaveError err = RestoreIntoTheRunningGame(first, kEntityListSelection);
    ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    std::vector<uint8_t> second;
    SaveAgainstNewBaseline(kEntityListSelection, second);
    EXPECT_EQ(first.size(), second.size());
    EXPECT_TRUE(first == second);
}

// A dialog that the save leaves out has its definition's texts after the restore; a dialog with an option's text set by
// the script (DFLG_TEXTSET) is saved, and after the restore that option has the text set and the others the definition's
TEST_F(SaveAgainstBaseline, DialogsTakeTheDefinitionsTextsButTheScripts)
{
    Game &game = Game::Current();
    const GameDef &def = game.Def();
    ScriptDialog dialog1 = DialogObject(1);
    Dialog_SetOptionText(&dialog1, 2, "Ask about the lighthouse");
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kSaveCmp_Dialogs, saved);
    bool ok = false;
    EXPECT_EQ(ObjectLine("Dialogs", 1), ObjectLines(SavedListObjects(saved, "Dialogs", ok)));

    EmptyScripts scripts(game);
    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    RestoredData r_data;
    HSaveError err = ReadIntoNewGame(saved, kSaveCmp_Dialogs, r_data, *incoming);
    EXPECT_TRUE(err) << err->FullMessage().GetCStr();
    for (int d = 0; d < kDialogCount; ++d)
    {
        for (int o = 0; o < kOptionCount; ++o)
        {
            SCOPED_TRACE(testing::Message() << "dialog " << d << " option " << o);
            const DialogOption &option = incoming->Dialogs[d].Options[o];
            if (d == 1 && o == 1)
            {
                EXPECT_STREQ("Ask about the lighthouse", option.Text.GetCStr());
                EXPECT_NE(0, option.Flags & DFLG_TEXTSET);
            }
            else
            {
                EXPECT_STREQ(def.Dialogs[d].Options[o].Text.GetCStr(), option.Text.GetCStr());
                EXPECT_EQ(def.Dialogs[d].Options[o].Flags, option.Flags);
            }
        }
    }
    EndGame(*incoming);
}

// The promise to a patched game: a save made on one definition, read into a game on a later one that changes two
// characters' definitions, gives the character that the play never changed the later definition's values, and the one
// that it changed its saved state whole, no field of the later definition (the test plays the loader: MutableDef)
TEST_F(SaveAgainstBaseline, UntouchedObjectTakesAPatchedDefinitionAndAPlayedOneItsSave)
{
    Game &game = Game::Current();
    const size_t untouched = 0;
    const size_t played = 2;
    AlterParts<CharacterDef, CharacterState>(game.Characters[played], FieldRole::Saved);
    const Character saved_played = game.Characters[played];
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kSaveCmp_Characters, saved);
    bool ok = false;
    EXPECT_EQ(ObjectLine("Characters", played), ObjectLines(SavedListObjects(saved, "Characters", ok)));

    // the patch: both characters' definitions change
    GameDef &def = game.MutableDef();
    for (size_t i : {untouched, played})
    {
        CharacterDef &ch = def.Characters[i];
        ch.X += 1000;
        ch.Y += 500;
        ch.Baseline = 77;
        ch.Name = "Patched";
    }
    Game patched(def);
    StartWholeGame(patched);

    EmptyScripts scripts(game);
    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    RestoredData r_data;
    HSaveError err = ReadIntoNewGame(saved, kSaveCmp_Characters, r_data, *incoming);
    EXPECT_TRUE(err) << err->FullMessage().GetCStr();
    const Character &restored_untouched = incoming->Characters[untouched];
    EXPECT_EQ("",
              JoinLines(DiffParts<CharacterDef, CharacterState>(patched.Characters[untouched], restored_untouched)));
    EXPECT_EQ(def.Characters[untouched].X, restored_untouched.X);
    EXPECT_STREQ("Patched", restored_untouched.Name.GetCStr());
    const Character &restored_played = incoming->Characters[played];
    EXPECT_EQ("", JoinLines(DiffFields<CharacterDef>(saved_played, restored_played, false)));
    EXPECT_EQ("", JoinLines(DiffFields<CharacterState>(saved_played, restored_played, false)));
    EXPECT_NE(def.Characters[played].X, restored_played.X);
    EXPECT_STRNE("Patched", restored_played.Name.GetCStr());
    EndGame(*incoming);
    EndGame(patched);
}

//-----------------------------------------------------------------------------
//
// The script names of the characters, inventory items, dialogs and mouse cursors (kSaveRev_ListNames): a save holds the
// name of every object of these lists, and a restore checks them against the game's definition, index by index, so that
// a patch that inserted, deleted or moved an object does not put a saved state on another object without a word
//
//-----------------------------------------------------------------------------

// Each of the four lists holds the script name of every object as the saving game's definition has it, the objects that
// the writer leaves out (equal to the baseline's) as well as the one it writes
TEST_F(SaveAgainstBaseline, ListsHoldTheScriptNameOfEveryObjectWrittenOrNot)
{
    Game &game = Game::Current();
    GiveEveryObjectAScriptName(Definition());
    StartForRestore();
    AlterFields<CharacterState>(game.Characters[1]);
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kEntityListSelection, saved);
    for (const NamedList &list : NamedLists())
    {
        SCOPED_TRACE(list.Block);
        bool ok = false;
        std::vector<std::string> names;
        const std::string objects = ObjectLines(SavedListObjects(saved, list.Block, ok, &names));
        EXPECT_TRUE(ok);
        EXPECT_EQ(list.Block == "Characters" ? ObjectLine("Characters", 1) : std::string(), objects);
        std::vector<std::string> expected;
        for (size_t i = 0; i < list.Length; ++i)
            expected.emplace_back(list.ScriptName(Definition(), i).GetCStr());
        EXPECT_EQ(expected, names);
    }
}

// A game whose definition has two objects of a list swapped (same count) refuses a save made before the swap: each saved
// state would go to the other object. The first index that differs is reported with both names, whatever the restore's
// flags allow, and the game that was running goes on as it was. The save leaves out every object: the names are checked
// all the same.
TEST_F(SaveAgainstBaseline, RestoreIsRefusedWhenTheGameHasTwoObjectsSwapped)
{
    Game &game = Game::Current();
    GiveEveryObjectAScriptName(Definition());
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kEntityListSelection, saved);
    for (const NamedList &list : NamedLists())
    {
        SCOPED_TRACE(list.Block);
        String &first = list.ScriptName(Definition(), 0);
        String &second = list.ScriptName(Definition(), 1);
        const String in_save = first;
        std::swap(first, second);
        ExpectRefusedAsNotFittingTheGame(saved, kEntityListSelection, NameMismatch(list.Block, 0, in_save, first),
                                         false);
        std::swap(first, second);
    }
}

// A game whose definition renamed one object of a list refuses the save too: a rename cannot be told from an object
// that a patch put in the place of another
TEST_F(SaveAgainstBaseline, RestoreIsRefusedWhenTheGameHasAnObjectRenamed)
{
    Game &game = Game::Current();
    GiveEveryObjectAScriptName(Definition());
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kEntityListSelection, saved);
    for (const NamedList &list : NamedLists())
    {
        SCOPED_TRACE(list.Block);
        const size_t last = list.Length - 1;
        String &name = list.ScriptName(Definition(), last);
        const String in_save = name;
        name = String::FromFormat("%sRenamed", in_save.GetCStr());
        ExpectRefusedAsNotFittingTheGame(saved, list.Selection, NameMismatch(list.Block, last, in_save, name), false);
        name = in_save;
    }
}

// The prescan of a save (Game.ScanSaveSlots) refuses a save whose names differ from the game's as the restore does,
// with the same message: the slot is not listed
TEST_F(SaveAgainstBaseline, PrescanRefusesSwappedObjectsAsTheRestoreDoes)
{
    Game &game = Game::Current();
    GiveEveryObjectAScriptName(Definition());
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kEntityListSelection, saved);
    for (const NamedList &list : NamedLists())
    {
        SCOPED_TRACE(list.Block);
        String &first = list.ScriptName(Definition(), 0);
        String &second = list.ScriptName(Definition(), 1);
        const String in_save = first;
        std::swap(first, second);
        ExpectRefusedAsNotFittingTheGame(saved, kEntityListSelection, NameMismatch(list.Block, 0, in_save, first),
                                         true);
        std::swap(first, second);
    }
}

// A game that has one more character at the end of its list, the others' names as the save has them, reads the save
// when the restore allows a save with fewer objects (the game's script has validate_restored_save): the saved
// characters take the save, the new one has a new game's state. Without the allowance the count refuses the save, as it
// did before the names (the names are not reached).
TEST_F(SaveAgainstBaseline, CharacterAddedAtTheEndKeepsANewGamesState)
{
    Game &game = Game::Current();
    AlterFields<CharacterState>(game.Characters[1]);
    const Character saved_played = game.Characters[1];
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kSaveCmp_Characters, saved);

    // the patch: a character added at the end (the test plays the loader: MutableDef)
    GameDef &def = game.MutableDef();
    def.CharacterCount = kCharacterCount + 1;
    def.Characters.emplace_back();
    def.Characters.back().ScriptName = "cNewcomer";
    def.Characters.back().Name = "Newcomer";
    def.Characters.back().View = -1;
    Game patched(def);
    StartWholeGame(patched);

    EmptyScripts scripts(game);
    {
        std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
        RestoredData r_data;
        r_data.Result.RestoreFlags = kSaveRestore_AllowMismatchLess;
        HSaveError err = ReadIntoNewGame(saved, kSaveCmp_Characters, r_data, *incoming);
        EXPECT_TRUE(err) << err->FullMessage().GetCStr();
        EXPECT_NE(0, r_data.Result.RestoreFlags & kSaveRestore_MissingDataInSave);
        EXPECT_EQ(static_cast<uint32_t>(kCharacterCount), r_data.DataCounts.Characters);
        ASSERT_EQ(static_cast<size_t>(kCharacterCount + 1), incoming->Characters.size());
        EXPECT_EQ("", JoinLines(DiffFields<CharacterState>(saved_played, incoming->Characters[1], false)));
        EXPECT_EQ("", JoinLines(DiffParts<CharacterDef, CharacterState>(patched.Characters[kCharacterCount],
                                                                        incoming->Characters[kCharacterCount])));
        EndGame(*incoming);
    }
    {
        std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
        RestoredData r_data;
        HSaveError err = ReadIntoNewGame(saved, kSaveCmp_Characters, r_data, *incoming);
        ASSERT_FALSE(err);
        const std::string message = err->FullMessage().GetCStr();
        EXPECT_NE(std::string::npos, message.find("Mismatching number of Characters (game: 4, save: 3).")) << message;
        EXPECT_EQ(std::string::npos, message.find("Mismatching Characters:")) << message;
        EndGame(*incoming);
    }
    EndGame(patched);
}

//-----------------------------------------------------------------------------
//
// The "GUI" block (kSaveRev_GuiRecords): the GUIs and their six lists of controls as entity lists, with their script
// names, then the button animations
//
//-----------------------------------------------------------------------------

// The "GUI" block holds the GUIs and controls that differ from a new game's, as the entity lists do. A new game's block
// holds none, with every list's length, each GUI's control count and every object's script name; a GUI and a label that
// the script changed are the two objects it holds, each with every record type of its class; read into a new game, the
// save gives the GUIs and controls of the game that wrote it. The block's schema has the record types of every class (the
// test's GuiParts, as savegame_blocks.cpp states them) and the button animations'.
TEST_F(SaveAgainstBaseline, GuiBlockHoldsTheGuisAndControlsThatDifferFromANewGame)
{
    Game &game = Game::Current();
    GiveEveryGuiAScriptName(Definition());
    StartForRestore();
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kSaveCmp_GUI, saved);
    SavedGuiBlock block = ReadSavedGuiBlock(saved);
    ASSERT_TRUE(block.Ok);
    EXPECT_EQ(std::vector<int64_t>(SavedGuiBlock::kListCount, kGuiCount), block.Lengths);
    EXPECT_EQ(std::vector<int64_t>(kGuiCount, static_cast<int64_t>(std::size(kControlTypes))), block.ControlCounts);
    ASSERT_EQ(SavedGuiBlock::kListCount, block.Names.size());
    for (size_t list = 0; list < SavedGuiBlock::kListCount; ++list)
        EXPECT_EQ(GuiNames(Definition(), list), block.Names[list]) << "list " << list;
    ASSERT_EQ(SavedGuiBlock::kListCount, block.Objects.size());
    for (size_t list = 0; list < SavedGuiBlock::kListCount; ++list)
        EXPECT_EQ("", ObjectLines(block.Objects[list])) << "list " << list;
    EXPECT_TRUE(block.Animations.empty());

    ScriptGUI gui1 = GuiObject(1);
    GUI_SetX(&gui1, 77);
    Label_SetTextColor(&game.GuiLabels[0], 99);
    SaveAgainstNewBaseline(kSaveCmp_GUI, saved);
    block = ReadSavedGuiBlock(saved);
    ASSERT_TRUE(block.Ok);
    ASSERT_EQ(SavedGuiBlock::kListCount, block.Objects.size());
    const std::vector<std::string> gui_types = GuiMainParts::Names();
    const std::vector<std::string> label_types = GuiLabelParts::Names();
    for (size_t list = 0; list < SavedGuiBlock::kListCount; ++list)
    {
        const std::string expected = list == 0   ? ObjectLines({{1, gui_types}})
                                     : list == 2 ? ObjectLines({{0, label_types}})
                                                 : std::string();
        EXPECT_EQ(expected, ObjectLines(block.Objects[list])) << "list " << list;
    }
    std::set<std::string> types;
    for (const std::vector<std::string> &names :
         {GuiMainParts::Names(), GuiButtonParts::Names(), GuiLabelParts::Names(), GuiInvWindowParts::Names(),
          GuiSliderParts::Names(), GuiTextBoxParts::Names(), GuiListBoxParts::Names()})
        types.insert(names.begin(), names.end());
    // the animation's record, with the types that it holds
    for (const char *name :
         {AnimatingGUIButton::Fields().Name, ViewAnimateParams::Fields().Name, AnimFlowParams::Fields().Name})
        types.insert(name);
    EXPECT_EQ(types, std::set<std::string>(block.TypeNames.begin(), block.TypeNames.end()));

    EmptyScripts scripts(game);
    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    RestoredData r_data;
    HSaveError err = ReadIntoNewGame(saved, kSaveCmp_GUI, r_data, *incoming);
    EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
    ClearGuiRedrawFlags(game);
    ClearGuiRedrawFlags(*incoming);
    std::vector<std::string> lines;
    AddGuiLines(lines, *incoming, game);
    EXPECT_TRUE(lines.empty()) << lines.front();
    EXPECT_EQ(77, incoming->Guis[1].GetX());
    EXPECT_EQ(static_cast<uint32_t>(kGuiCount), r_data.DataCounts.GUIs);
    EXPECT_EQ(std::vector<uint32_t>(kGuiCount, static_cast<uint32_t>(std::size(kControlTypes))),
              r_data.DataCounts.GUIControls);
    EndGame(*incoming);
}

// A game whose definition has another script name at an index of the GUIs or of a list of controls refuses a save made
// before, restored or prescanned, with both names, as the entity lists do
TEST_F(SaveAgainstBaseline, RestoreIsRefusedWhenAGuiOrAControlHasAnotherName)
{
    Game &game = Game::Current();
    GiveEveryGuiAScriptName(Definition());
    StartForRestore();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    std::vector<uint8_t> saved;
    SaveAgainstNewBaseline(kSaveCmp_GUI, saved);
    GameDef &def = Definition();

    // two GUIs swapped
    const String first = def.Guis[0].GetName();
    const String second = def.Guis[1].GetName();
    def.Guis[0].SetName(second);
    def.Guis[1].SetName(first);
    ExpectRefusedAsNotFittingTheGame(saved, kSaveCmp_GUI, NameMismatch("GUIs", 0, first, second), false);
    ExpectRefusedAsNotFittingTheGame(saved, kSaveCmp_GUI, NameMismatch("GUIs", 0, first, second), true);
    def.Guis[0].SetName(first);
    def.Guis[1].SetName(second);

    // a button renamed
    const String in_save = def.GuiButtons[1].GetName();
    const String renamed = "bRenamed";
    def.GuiButtons[1].SetName(renamed);
    ExpectRefusedAsNotFittingTheGame(saved, kSaveCmp_GUI, NameMismatch("GUI Buttons", 1, in_save, renamed), false);
    ExpectRefusedAsNotFittingTheGame(saved, kSaveCmp_GUI, NameMismatch("GUI Buttons", 1, in_save, renamed), true);
    def.GuiButtons[1].SetName(in_save);
}

// A save whose GUIs and controls hold numbers outside what they index (a GUI's control under the mouse and its pressed
// one, a list box's selected and top items, an inventory window's top item and character) is read, and the game read
// into has a new game's values of those; an animation of a button that the game does not have is dropped, the other one
// kept
TEST_F(SaveAgainstBaseline, GuiNumbersOutOfRangeGetANewGamesValues)
{
    Game &game = Game::Current();
    GUIState &gui_state = game.Guis[1].MutableRecord<GUIState>();
    gui_state.MouseOverControl = 40;
    gui_state.MouseDownControl = 41;
    GUIListBoxState &box = game.GuiListBoxes[0].MutableRecord<GUIListBoxState>();
    ASSERT_EQ(0u, game.GuiListBoxes[0].GetItemCount());
    box.SelectedItem = 5;
    box.TopItem = 7;
    game.GuiInvWindows[1].MutableRecord<GUIInvWindowState>().TopItem = -3;
    game.GuiInvWindows[1].MutableRecord<GUIInvWindowDef>().CharacterID = 99;
    AnimatingGUIButton kept;
    kept.GuiID = 1;
    kept.ControlID = 0; // GUI 1's first control is the button 1 (MakeGuis)
    kept.ButtonID = 1;
    kept.View = kFramedView;
    kept.Loop = 0;
    kept.Frame = 1;
    AnimatingGUIButton dropped = kept;
    dropped.ButtonID = 9;
    game.ButtonAnimations = {kept, dropped};
    std::vector<uint8_t> saved;
    std::string error;
    ASSERT_TRUE(Save(kSaveCmp_GUI, saved, error)) << error;
    game.ButtonAnimations.clear();

    EmptyScripts scripts(game);
    std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
    RestoredData r_data;
    HSaveError err = ReadIntoNewGame(saved, kSaveCmp_GUI, r_data, *incoming);
    EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
    const GUIState &new_gui = incoming->Guis[1].Record<GUIState>();
    EXPECT_EQ(GUIState().MouseOverControl, new_gui.MouseOverControl);
    EXPECT_EQ(GUIState().MouseDownControl, new_gui.MouseDownControl);
    EXPECT_EQ(-1, incoming->GuiListBoxes[0].GetSelectedItem());
    EXPECT_EQ(GUIListBoxState().SelectedItem, incoming->GuiListBoxes[0].Record<GUIListBoxState>().SelectedItem);
    EXPECT_EQ(0, incoming->GuiListBoxes[0].GetTopItem());
    EXPECT_EQ(0, incoming->GuiInvWindows[1].GetTopItem());
    EXPECT_EQ(Definition().GuiInvWindows[1].Record<GUIInvWindowDef>().CharacterID,
              incoming->GuiInvWindows[1].Record<GUIInvWindowDef>().CharacterID);
    ASSERT_EQ(1u, incoming->ButtonAnimations.size());
    EXPECT_EQ("", JoinLines(DiffFields(kept, incoming->ButtonAnimations[0])));
    EndGame(*incoming);
}

//-----------------------------------------------------------------------------
//
// The blocks of the lists that grow during play (PLAN.md 5.12 step 4): the room states, the loaded room with the
// temporary room's state, the move lists and the overlays, written as records from the running game and read into a
// game started as a restore starts it; the rooms' script names, which a save holds and a restore checks against the
// room files (CheckRestoredRoomNames), and the reader of a room file's names (ReadRoomFileScriptNames)
//
//-----------------------------------------------------------------------------

namespace
{

// The lists of SavedRoomNames with the names that the restore's messages give them
const struct
{
    const char *Name;
    std::vector<String> SavedRoomNames::*List;
} kRoomNameLists[] = {{"Objects", &SavedRoomNames::Objects},
                      {"Hotspots", &SavedRoomNames::Hotspots},
                      {"Regions", &SavedRoomNames::Regions},
                      {"Walkable Areas", &SavedRoomNames::WalkAreas},
                      {"Walk-behinds", &SavedRoomNames::WalkBehinds}};

// Script names of their own for every entity of a state: "r<room>_<list><index>"
SavedRoomNames NamesFor(int room, const RoomState &state)
{
    SavedRoomNames names = RoomNamesOf(state);
    for (const auto &list : kRoomNameLists)
    {
        std::vector<String> &names_of_list = names.*list.List;
        for (size_t i = 0; i < names_of_list.size(); ++i)
            names_of_list[i] = String::FromFormat("r%d_%s%zu", room, list.Name, i);
    }
    return names;
}

// A room definition with these script names, as a room file gives them (the objects' list of their length)
RoomDef DefinitionWithNames(const SavedRoomNames &names)
{
    RoomDef def;
    def.Objects.resize(names.Objects.size());
    for (size_t i = 0; i < names.Objects.size(); ++i)
        def.Objects[i].ScriptName = names.Objects[i];
    for (size_t i = 0; i < std::min<size_t>(names.Hotspots.size(), MAX_ROOM_HOTSPOTS); ++i)
        def.Hotspots[i].ScriptName = names.Hotspots[i];
    for (size_t i = 0; i < std::min<size_t>(names.Regions.size(), MAX_ROOM_REGIONS); ++i)
        def.Regions[i].ScriptName = names.Regions[i];
    for (size_t i = 0; i < std::min<size_t>(names.WalkAreas.size(), MAX_WALK_AREAS); ++i)
        def.WalkAreas[i].ScriptName = names.WalkAreas[i];
    for (size_t i = 0; i < std::min<size_t>(names.WalkBehinds.size(), MAX_WALK_BEHINDS); ++i)
        def.WalkBehinds[i].ScriptName = names.WalkBehinds[i];
    return def;
}

// The state as the blocks' reader gives it back: each object's ID is its index (the room's load gives the
// definition's); the derived fields are not compared (DiffFields without them)
RoomState AsRestored(const RoomState &state)
{
    RoomState restored = state;
    for (size_t i = 0; i < restored.Objects.size(); ++i)
        restored.Objects[i].ID = static_cast<int>(i);
    return restored;
}

// A bitmap of the size and depth, cleared to the color
std::shared_ptr<Bitmap> FilledBitmap(int width, int height, int color_depth, color_t color)
{
    auto bitmap = std::make_shared<Bitmap>(width, height, color_depth);
    bitmap->Clear(color);
    return bitmap;
}

// Whether two bitmaps have the same size, depth and pixels
bool SameBitmaps(const Bitmap *a, const Bitmap *b)
{
    if (!a || !b || a->GetWidth() != b->GetWidth() || a->GetHeight() != b->GetHeight() ||
        a->GetColorDepth() != b->GetColorDepth())
        return false;
    const size_t row = static_cast<size_t>(a->GetWidth()) * static_cast<size_t>(a->GetBPP());
    for (int y = 0; y < a->GetHeight(); ++y)
    {
        if (std::memcmp(a->GetScanLine(y), b->GetScanLine(y), row) != 0)
            return false;
    }
    return true;
}

// The indices that a queue of free move list slots holds, in its order
std::vector<uint32_t> QueuedIDs(std::queue<uint32_t> ids)
{
    std::vector<uint32_t> list;
    for (; !ids.empty(); ids.pop())
        list.push_back(ids.front());
    return list;
}

} // namespace

// Fixture: GameEntities started as a new game for a restore (StartForRestore), with what the blocks of this section
// hold given to the current game by the tests. The engine globals it touches besides GameEntities', reset in TearDown:
// none: the room states, the temporary room's state, the room's images and number, the move lists and the overlays
// are the fixture's game's, emptied in TearDown before the game is ended.
class RoomSaveBlocks : public GameEntities
{
protected:
    void SetUp() override
    {
        GameEntities::SetUp();
        StartForRestore();
    }

    void TearDown() override
    {
        Game &game = Game::Current();
        // the states hold handles that no pool has: dropped, not released (ResetRoomStates)
        for (std::unique_ptr<RoomState> &state : game.RoomStates)
            state.reset();
        game.GetRoom().TempState = RoomState();
        game.DisplayedRoom = -1;
        GameEntities::TearDown();
    }

    // Gives the objects of a state whose fields AlterFields changed (the view to NoView's neighbour) a view frame and a
    // sprite that the game has, other than a new object's: a restore gives a new object's to others
    // (FinishRestoredRoomObject)
    static void ShowWhatTheGameHas(RoomState &state)
    {
        for (RoomObject &obj : state.Objects)
        {
            obj.View = kFramedView;
            obj.Loop = kLoopCount - 1;
            obj.Frame = kFrameCount - 1;
            obj.Sprite = kCursorSprite;
        }
    }

    // Gives the current game a visited state of room room with object_count objects, every saved field altered times
    // times (AlterFields, ShowWhatTheGameHas) and its entities named for the room (NamesFor)
    static RoomState &MakeRoomState(int room, size_t object_count, int times)
    {
        RoomState &state = *GetRoomState(room);
        state.Objects.resize(object_count);
        for (int t = 0; t < times; ++t)
            AlterFields(state);
        ShowWhatTheGameHas(state);
        state.IsVisited = true;
        GiveRoomNames(NamesFor(room, state), state);
        return state;
    }

    // Writes the selection from the current game and reads it into a new game on its definition, as a restore reads a
    // save (ReadIntoNewGame: the names check runs there with the engine's room file reader, which finds no room files
    // in the fixture and leaves the states as read); the caller ends the game (EndGame)
    std::unique_ptr<Game> SaveAndRead(SaveCmpSelection cmp, RestoredData &r_data)
    {
        Game &game = Game::Current();
        std::vector<uint8_t> saved;
        std::string error;
        EXPECT_TRUE(Save(cmp, saved, error)) << error;
        EmptyScripts scripts(game);
        EXPECT_TRUE(scripts.IsReady());
        std::unique_ptr<Game> incoming = game.NewOnSameDefinition();
        HSaveError err = ReadIntoNewGame(saved, cmp, r_data, *incoming);
        EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
        return incoming;
    }

    // Changes every saved field of the tables in the game (AlterFields: the game state, the characters, inventory
    // items, dialogs, mouse cursors, the framed view and audio types, a room state of room 3, every record of the GUIs
    // and their controls and a button animation: AlterGuis), and values outside them (an option, the paused level, the
    // dialog bullet, the palette), keeping what a save's writer and reader need equal to a game started as new
    // ('started'): the length of the game state's list per audio type, the view's counts
    static void AlterTheWholeGame(Game &game, const Game &started)
    {
        AlterFields(game.Play);
        // the game state's list of one entry per audio type, which AlterFields makes one entry longer, cut back to a
        // started game's length: the reader keeps the length of the game that it reads into
        game.Play.DefaultAudioTypeVolumes.resize(started.Play.DefaultAudioTypeVolumes.size());
        AlterGuis(game);
        for (Character &ch : game.Characters)
            AlterParts<CharacterDef, CharacterState>(ch, FieldRole::Saved);
        for (InventoryItem &item : game.InventoryItems)
            AlterParts<InventoryItemDef, InventoryItemState>(item, FieldRole::Saved);
        for (Dialog &dialog : game.Dialogs)
        {
            AlterParts<DialogDef, DialogState>(dialog, FieldRole::Saved);
            // the save holds an option's text while its flags have DFLG_TEXTSET, which the engine sets with the text
            for (DialogOption &option : dialog.Options)
                option.Flags |= DFLG_TEXTSET;
        }
        for (MouseCursor &cursor : game.MouseCursors)
            AlterFields(cursor);
        // the framed view (EveryViewFrameFieldIsRestored); the counts stay the lists' lengths, which the save's writer
        // follows
        View &view = game.Views[kFramedView];
        AlterFields(view);
        view.LoopCount = static_cast<int>(view.Loops.size());
        for (ViewLoop &loop : view.Loops)
            loop.FrameCount = static_cast<int>(loop.Frames.size());
        for (AudioClipType &type : game.AudioClipTypes)
            AlterFields(type);
        RoomState &state = MakeRoomState(3, 2, 1);
        state = AsRestored(state);
        game.Options[OPT_DIALOGGAP] = 9;
        game.Paused = 1;
        game.DialogBulletSprite = 65;
        game.Palette[5] = {1, 2, 3, 0};
    }
};

// Two room states with objects, every saved field altered (the entities' enabled flags, properties, the script data,
// the background's shader...), their entities named, come back from "Room States" with every saved field and the
// saved names; a state of a room not visited is not saved
TEST_F(RoomSaveBlocks, RoomStatesComeBackWithEverySavedFieldAndTheirNames)
{
    Game &game = Game::Current();
    const RoomState &first = MakeRoomState(3, 2, 1);
    const RoomState &second = MakeRoomState(8, 3, 2);
    ASSERT_FALSE(DiffFields(first, RoomState()).empty());
    GetRoomState(9); // not visited
    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_Rooms, r_data);
    for (int room : {3, 8})
    {
        SCOPED_TRACE(testing::Message() << "room " << room);
        ASSERT_NE(nullptr, incoming->RoomStates[room].get());
        EXPECT_EQ("", JoinLines(DiffFields(AsRestored(*game.RoomStates[room]), *incoming->RoomStates[room], false)));
    }
    EXPECT_EQ(2u, incoming->RoomStates[3]->Objects.size());
    EXPECT_EQ(3u, incoming->RoomStates[8]->Objects.size());
    EXPECT_STREQ("r8_Objects2", incoming->RoomStates[8]->Objects[2].ScriptName.GetCStr());
    EXPECT_STREQ("r3_Walk-behinds4", incoming->RoomStates[3]->WalkBehinds[4].ScriptName.GetCStr());
    EXPECT_EQ(nullptr, incoming->RoomStates[9].get());
    EXPECT_FALSE(SavedFieldsEqual(second, RoomState()));
    EndGame(*incoming);
}

// The loaded room of a number without a state of its own (MAX_ROOMS or more) comes back from "Loaded Room State": its
// number, the background and the mask that the game changed (and no other), the regions' light and tint and the
// walkable areas' scaling that the script set, and the temporary room's state with every saved field and its names
TEST_F(RoomSaveBlocks, LoadedRoomComesBackWithItsChangedImagesAndTheTemporaryState)
{
    Game &game = Game::Current();
    Room &room = game.GetRoom();
    game.DisplayedRoom = MAX_ROOMS + 4;
    room.BgImages = {FilledBitmap(8, 6, 32, 0xFF102030), FilledBitmap(8, 6, 32, 0xFF405060)};
    room.BgModified = {false, true};
    room.WalkAreaMask = FilledBitmap(4, 3, 8, 5);
    room.WalkAreaMask->GetScanLineForWriting(1)[2] = 7;
    room.RegionMask = FilledBitmap(4, 3, 8, 2);
    room.MaskModified[kRoomAreaWalkable] = true;
    RoomState &temp = room.TempState;
    temp.Objects.resize(2);
    AlterFields(temp);
    ShowWhatTheGameHas(temp);
    temp.IsVisited = true;
    GiveRoomNames(NamesFor(game.DisplayedRoom, temp), temp);
    // the loaded room's regions and walkable areas, which are the temporary state's while it is bound
    room.SetState(&temp);
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        room.Regions[i].Light = -20 - i;
        room.Regions[i].Tint = 100 + i;
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        room.WalkAreas[i].ScalingFar = -5 - i;
        room.WalkAreas[i].ScalingNear = 7 + i;
    }
    // what the temporary state's record holds: the values that the room file gives again are a new state's
    RoomState expected = AsRestored(temp);
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        expected.Regions[i].Light = RoomRegion().Light;
        expected.Regions[i].Tint = RoomRegion().Tint;
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        expected.WalkAreas[i].ScalingFar = RoomWalkableArea().ScalingFar;
        expected.WalkAreas[i].ScalingNear = RoomWalkableArea().ScalingNear;
    }

    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_ThisRoom, r_data);
    room.SetState(nullptr);
    EXPECT_EQ(MAX_ROOMS + 4, r_data.Room);
    EXPECT_EQ(MAX_ROOMS + 4, r_data.DataCounts.Room);
    ASSERT_EQ(2u, r_data.RoomBkgScene.size());
    EXPECT_EQ(nullptr, r_data.RoomBkgScene[0].get());
    EXPECT_TRUE(SameBitmaps(room.BgImages[1].get(), r_data.RoomBkgScene[1].get()));
    for (int i = 0; i < kNumRoomAreaTypes; ++i)
    {
        SCOPED_TRACE(testing::Message() << "mask " << i);
        if (i == kRoomAreaWalkable)
            EXPECT_TRUE(SameBitmaps(room.WalkAreaMask.get(), r_data.RoomMask[i].get()));
        else
            EXPECT_EQ(nullptr, r_data.RoomMask[i].get());
    }
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        EXPECT_EQ(-20 - i, r_data.RoomLightLevels[i]) << "region " << i;
        EXPECT_EQ(100 + i, r_data.RoomTintLevels[i]) << "region " << i;
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        EXPECT_EQ(-5 - i, r_data.RoomZoomLevels1[i]) << "walkable area " << i;
        EXPECT_EQ(7 + i, r_data.RoomZoomLevels2[i]) << "walkable area " << i;
    }
    EXPECT_EQ("", JoinLines(DiffFields(expected, incoming->GetRoom().TempState, false)));
    EndGame(*incoming);
}

// A save made in a room with a state of its own holds no temporary state: the restored game's is a new one
TEST_F(RoomSaveBlocks, LoadedRoomWithAStateOfItsOwnHoldsNoTemporaryState)
{
    Game &game = Game::Current();
    game.DisplayedRoom = 5;
    RoomState &temp = game.GetRoom().TempState;
    temp.Objects.resize(1);
    AlterFields(temp);
    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_ThisRoom, r_data);
    EXPECT_EQ(5, r_data.Room);
    EXPECT_EQ("", JoinLines(DiffFields(RoomState(), incoming->GetRoom().TempState)));
    EndGame(*incoming);
}

// The move lists come back at their indices, every saved field altered and the position derived again
// (ComputeCurrentPos), with an empty slot between two lists and one at the end: the list keeps its length, and the empty
// slots above MoveState::kNoMoveList are the free ones that add_movelist takes, in the order of their indices
TEST_F(RoomSaveBlocks, MoveListsComeBackWithTheirEmptySlotsFree)
{
    Game &game = Game::Current();
    game.MoveLists.Lists.clear();
    game.MoveLists.FreeIDs = std::queue<uint32_t>();
    for (int i = 1; i <= 4; ++i)
    {
        MoveList list;
        ASSERT_TRUE(MoveListOp::CalculateMoveList(list, {Point(1, 2), Point(30 + i, 40), Point(50, 20 + i)}, 2.f + i,
                                                  3.f, kMoveStage_Direct,
                                                  RunPathParams(kAnimFlow_Once, kAnimDirForward)));
        AlterFields(list);
        // the third list in progress, the others finished: both ways of deriving the position
        list.Done = i == 3 ? 0 : 1;
        list.ComputeCurrentPos();
        ASSERT_EQ(static_cast<uint32_t>(i), add_movelist(std::move(list)));
    }
    remove_movelist(4);
    remove_movelist(2);
    ASSERT_EQ((std::vector<uint32_t>{4, 2}), QueuedIDs(game.MoveLists.FreeIDs));

    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_ThisRoom, r_data);
    ASSERT_EQ(game.MoveLists.Lists.size(), incoming->MoveLists.Lists.size());
    for (size_t i = 0; i < game.MoveLists.Lists.size(); ++i)
    {
        SCOPED_TRACE(testing::Message() << "move list " << i);
        EXPECT_EQ("", JoinLines(DiffFields(game.MoveLists.Lists[i], incoming->MoveLists.Lists[i])));
    }
    EXPECT_FALSE(incoming->MoveLists.Lists[1].IsEmpty());
    EXPECT_TRUE(incoming->MoveLists.Lists[2].IsEmpty());
    EXPECT_FALSE(incoming->MoveLists.Lists[3].IsEmpty());
    EXPECT_TRUE(incoming->MoveLists.Lists[4].IsEmpty());
    EXPECT_EQ((std::vector<uint32_t>{2, 4}), QueuedIDs(incoming->MoveLists.FreeIDs));
    EndGame(*incoming);
}

// The overlays come back at their IDs, every saved field altered, with the gap between their IDs a free slot, and an
// overlay's animation with every saved field
TEST_F(RoomSaveBlocks, OverlaysComeBackAtTheirIdsWithTheirAnimation)
{
    Game &game = Game::Current();
    const int ids[] = {OVER_FIRSTFREE + 1, OVER_FIRSTFREE + 3};
    for (int n = 0; n < 2; ++n)
    {
        ScreenOverlayState state;
        for (int t = 0; t <= n; ++t)
            AlterFields(state);
        state.ID = ids[n];
        // a shared sprite: the overlay frees no dynamic sprite when it goes
        state.Flags |= kOver_SpriteShared;
        get_overlays().Set(ScreenOverlay(state), ids[n]);
    }
    AnimatedOverlayState anim;
    AlterFields(anim);
    anim.OverlayID = ids[1];
    AddAnimatedOverlay(AnimatedOverlay(anim));

    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_Overlays, r_data);
    const auto &saved = game.Overlays.ByID;
    const auto &restored = incoming->Overlays.ByID;
    ASSERT_EQ(saved.size(), restored.size());
    for (int32_t id = 0; id < static_cast<int32_t>(saved.size()); ++id)
    {
        SCOPED_TRACE(testing::Message() << "overlay " << id);
        EXPECT_EQ(saved.IsInUse(id), restored.IsInUse(id));
        if (saved.IsInUse(id) && restored.IsInUse(id))
            EXPECT_EQ("", JoinLines(DiffFields(saved[id].GetState(), restored[id].GetState())));
    }
    EXPECT_FALSE(restored.IsInUse(OVER_FIRSTFREE + 2));
    EXPECT_TRUE(restored.IsInUse(ids[0]));
    size_t animations = 0;
    for (const AnimatedOverlay &restored_anim : incoming->Overlays.Animations)
    {
        if (restored_anim.GetOverID() < 0)
            continue;
        ++animations;
        EXPECT_EQ("", JoinLines(DiffFields(anim, restored_anim.GetState())));
    }
    EXPECT_EQ(1u, animations);
    ASSERT_GT(incoming->Overlays.AnimationOfOverlay.size(), static_cast<size_t>(ids[1]));
    EXPECT_NE(SIZE_MAX, incoming->Overlays.AnimationOfOverlay[ids[1]]);
    EndGame(*incoming);
}

// A room's script names are a check, as the game lists' are: for each of the five lists, a room file whose entity at
// one index has another name than the save holds refuses the restore, with the list and both names
TEST_F(RoomSaveBlocks, RestoreIsRefusedWhenARoomFileHasAnotherNameAtAnIndex)
{
    MakeRoomState(5, 3, 1);
    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_Rooms, r_data);
    const SavedRoomNames saved = RoomNamesOf(*incoming->RoomStates[5]);
    EXPECT_STREQ("r5_Objects2", saved.Objects[2].GetCStr());
    for (const auto &list : kRoomNameLists)
    {
        SCOPED_TRACE(list.Name);
        SavedRoomNames in_file = saved;
        (in_file.*list.List)[2] = "oKey";
        std::vector<int> rooms_read;
        HSaveError err = CheckRestoredRoomNames(*incoming, kSaveCmp_Rooms, r_data,
                                                [&](int room_id, RoomDef &def) -> HError
                                                {
                                                    rooms_read.push_back(room_id);
                                                    def = DefinitionWithNames(in_file);
                                                    return HError::None();
                                                });
        ASSERT_FALSE(err);
        EXPECT_EQ(kSvgErr_GameContentAssertion, err->Code());
        const String expected = String::FromFormat(
            "Mismatching Room 5 %s: #2 is \"r5_%s2\" in the save and \"oKey\" in the game.", list.Name, list.Name);
        EXPECT_NE(std::string::npos, std::string(err->FullMessage().GetCStr()).find(expected.GetCStr()))
            << err->FullMessage().GetCStr();
        EXPECT_EQ(std::vector<int>{5}, rooms_read);
    }
    EndGame(*incoming);
}

// The room file of the temporary room (a number of MAX_ROOMS or more) is read and checked too, for a restore that takes
// "Loaded Room State"
TEST_F(RoomSaveBlocks, TemporaryRoomsNamesAreCheckedWithTheLoadedRoom)
{
    Game &game = Game::Current();
    game.DisplayedRoom = MAX_ROOMS + 2;
    RoomState &temp = game.GetRoom().TempState;
    temp.Objects.resize(1);
    GiveRoomNames(NamesFor(game.DisplayedRoom, temp), temp);
    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_ThisRoom, r_data);
    SavedRoomNames in_file = RoomNamesOf(temp);
    in_file.Hotspots[3] = "hOther";
    std::vector<int> rooms_read;
    HSaveError err = CheckRestoredRoomNames(*incoming, kSaveCmp_ThisRoom, r_data,
                                            [&](int room_id, RoomDef &def) -> HError
                                            {
                                                rooms_read.push_back(room_id);
                                                def = DefinitionWithNames(in_file);
                                                return HError::None();
                                            });
    ASSERT_FALSE(err);
    EXPECT_NE(std::string::npos,
              std::string(err->FullMessage().GetCStr())
                  .find(String::FromFormat("Mismatching Room %d Hotspots: #3 is \"r%d_Hotspots3\" in "
                                           "the save and \"hOther\" in the game.",
                                           MAX_ROOMS + 2, MAX_ROOMS + 2)
                            .GetCStr()))
        << err->FullMessage().GetCStr();
    EXPECT_EQ(std::vector<int>{MAX_ROOMS + 2}, rooms_read);
    EndGame(*incoming);
}

// A room whose file has more objects than the saved state passes (the room's load grows the state), and so does a
// room whose file cannot be read: its state keeps the saved names, and a warning goes to the log
TEST_F(RoomSaveBlocks, LongerListInTheRoomFileAndAnUnreadableRoomPass)
{
    MakeRoomState(5, 3, 1);
    MakeRoomState(6, 2, 1);
    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kSaveCmp_Rooms, r_data);
    SavedRoomNames room5 = RoomNamesOf(*incoming->RoomStates[5]);
    room5.Objects.emplace_back("oNewcomer");
    const SavedRoomNames room6 = RoomNamesOf(*incoming->RoomStates[6]);
    std::vector<int> rooms_read;
    HSaveError err = CheckRestoredRoomNames(*incoming, kSaveCmp_Rooms, r_data,
                                            [&](int room_id, RoomDef &def) -> HError
                                            {
                                                rooms_read.push_back(room_id);
                                                if (room_id != 5)
                                                    return new Error(String("no such room file"));
                                                def = DefinitionWithNames(room5);
                                                return HError::None();
                                            });
    EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
    EXPECT_EQ((std::vector<int>{5, 6}), rooms_read);
    EXPECT_EQ(3u, incoming->RoomStates[5]->Objects.size());
    EXPECT_EQ("", JoinLines(DiffFields(room6, RoomNamesOf(*incoming->RoomStates[6]))));
    EndGame(*incoming);
}

// A restore that takes neither "Room States" nor "Loaded Room State" from the save reads no room file
TEST_F(RoomSaveBlocks, SelectionWithoutTheRoomsReadsNoRoomFile)
{
    Game &game = Game::Current();
    MakeRoomState(5, 1, 1);
    game.DisplayedRoom = MAX_ROOMS + 1;
    RestoredData r_data;
    std::unique_ptr<Game> incoming =
        SaveAndRead(static_cast<SaveCmpSelection>(kSaveCmp_Rooms | kSaveCmp_ThisRoom), r_data);
    ASSERT_NE(nullptr, incoming->RoomStates[5].get());
    std::vector<int> rooms_read;
    // no file read: nothing is checked, only the rooms asked for are counted
    const auto reader = [&](int room_id, RoomDef &) -> HError
    {
        rooms_read.push_back(room_id);
        return new Error(String("not read"));
    };
    const SaveCmpSelection without_rooms =
        static_cast<SaveCmpSelection>(kSaveCmp_All & ~(kSaveCmp_Rooms | kSaveCmp_ThisRoom));
    EXPECT_TRUE(CheckRestoredRoomNames(*incoming, without_rooms, r_data, reader));
    EXPECT_TRUE(rooms_read.empty());
    EXPECT_TRUE(CheckRestoredRoomNames(*incoming, kSaveCmp_All, r_data, reader));
    EXPECT_EQ((std::vector<int>{5, MAX_ROOMS + 1}), rooms_read);
    EndGame(*incoming);
}

// A game whose every saved field of the tables is changed (AlterFields: the game state, the characters, inventory items,
// dialogs, mouse cursors, the framed view and audio types, a room state, every record of the GUIs and their controls and
// a button animation: AlterGuis), with values outside them changed too (an option, the paused level, the dialog bullet,
// the palette), comes back the same through a save of every block that a game without scripts has (kWholeSaveBlocks),
// read as a restore reads it: the fields in which the game read from the blocks differs from a game started as new are
// those of the game written (ChangedFields, without the derived fields). What the reader keeps aside (the lines
// "RestoredData.") is not compared: the game written has none.
TEST_F(RoomSaveBlocks, WholeGameComesBackTheSameThroughTheBlocks)
{
    StartWithSpriteFile();
    StartForRestore();
    Game &game = Game::Current();
    std::unique_ptr<Game> started = game.NewOnSameDefinition();
    StartWholeGame(*started);
    AlterTheWholeGame(game, *started);

    RestoredData r_data;
    std::unique_ptr<Game> incoming = SaveAndRead(kWholeSaveBlocks, r_data);
    // the GUIs' redraw flags (Transient), which the reader sets on what it reads
    for (Game *of : {&game, started.get(), incoming.get()})
        ClearGuiRedrawFlags(*of);
    const RestoredData no_data;
    const auto game_lines = [](std::vector<std::string> lines)
    {
        lines.erase(std::remove_if(lines.begin(), lines.end(),
                                   [](const std::string &line) { return line.rfind("RestoredData.", 0) == 0; }),
                    lines.end());
        return lines;
    };
    const std::vector<std::string> written_lines = game_lines(ChangedFields(game, no_data, *started, no_data));
    const std::vector<std::string> read_lines = game_lines(ChangedFields(*incoming, r_data, *started, no_data));
    EndGame(*started);
    EndGame(*incoming);
    EXPECT_LT(500u, written_lines.size());
    // among them the three that the "GUI" block lost before it was records: a button's image offset (in no save), a
    // control's fractional rotation (saved as an integer), a list box's top item (read and then set to 0)
    for (const char *line : {"GuiButtons[0].ImageOffsetX: 1 != 0", "GuiButtons[1].ImageOffsetY: 1 != 0",
                             "GuiLabels[0].Rotation: 12.5 != 0", "GuiListBoxes[1].TopItem: 2 != 0"})
    {
        EXPECT_NE(written_lines.end(), std::find(written_lines.begin(), written_lines.end(), line)) << line;
        EXPECT_NE(read_lines.end(), std::find(read_lines.begin(), read_lines.end(), line)) << line;
    }
    std::string differ;
    const std::set<std::string> in_written(written_lines.begin(), written_lines.end());
    const std::set<std::string> in_read(read_lines.begin(), read_lines.end());
    for (const std::string &line : written_lines)
    {
        if (in_read.count(line) == 0)
            differ += "  lost: " + line + "\n";
    }
    for (const std::string &line : read_lines)
    {
        if (in_written.count(line) == 0)
            differ += "  gained: " + line + "\n";
    }
    EXPECT_EQ("", differ);
}

// Not a check: writes the seeds of the save reader's fuzz target (Engine/test/save_fuzz.cpp) to the directory that
// AGS_FUZZ_SEEDS names, and is skipped without it (Script/linux_jobs.sh fuzz sets it). The game is the one the fuzz
// target starts (StartWithSpriteFile, StartForRestore, an empty global script), so that the saves pass its checks of
// the script names. Whole save files (SaveGame): of the game as new ("new.sav"), and of the game with every saved field
// of the tables altered (AlterTheWholeGame), a loaded room with a temporary state and changed images, two move lists,
// an overlay with its animation, a dynamic sprite that a script object holds and a script object of the script's,
// written plain ("whole.sav") and deflated ("whole_deflate.sav").
TEST_F(RoomSaveBlocks, WritesTheFuzzSeedsWhenAsked)
{
    const char *dir = std::getenv("AGS_FUZZ_SEEDS");
    if (!dir || !*dir)
        GTEST_SKIP() << "AGS_FUZZ_SEEDS is not set";
    StartWithSpriteFile();
    StartForRestore();
    Game &game = Game::Current();
    EmptyScripts scripts(game);
    ASSERT_TRUE(scripts.IsReady());
    const auto save = [dir](const char *name, bool compress)
    {
        HSaveError err = SaveGame(Path::ConcatPaths(dir, name), "fuzz seed", nullptr, kSaveCmp_All, compress);
        EXPECT_TRUE(err) << name << ": " << (err ? "" : err->FullMessage().GetCStr());
    };
    save("new.sav", false);

    std::unique_ptr<Game> started = game.NewOnSameDefinition();
    StartWholeGame(*started);
    AlterTheWholeGame(game, *started);
    EndGame(*started);
    // the loaded room, of a number without a state of its own (LoadedRoomComesBackWithItsChangedImagesAndTheTemporaryState)
    Room &room = game.GetRoom();
    game.DisplayedRoom = MAX_ROOMS + 4;
    room.BgImages = {FilledBitmap(8, 6, 32, 0xFF102030), FilledBitmap(8, 6, 32, 0xFF405060)};
    room.BgModified = {false, true};
    room.WalkAreaMask = FilledBitmap(4, 3, 8, 5);
    room.MaskModified[kRoomAreaWalkable] = true;
    RoomState &temp = room.TempState;
    temp.Objects.resize(2);
    AlterFields(temp);
    ShowWhatTheGameHas(temp);
    temp.IsVisited = true;
    GiveRoomNames(NamesFor(game.DisplayedRoom, temp), temp);
    room.SetState(&temp);
    // two move lists, one in progress (MoveListsComeBackWithTheirEmptySlotsFree)
    for (int i = 1; i <= 2; ++i)
    {
        MoveList list;
        ASSERT_TRUE(MoveListOp::CalculateMoveList(list, {Point(1, 2), Point(30 + i, 40), Point(50, 20 + i)}, 2.f + i,
                                                  3.f, kMoveStage_Direct,
                                                  RunPathParams(kAnimFlow_Once, kAnimDirForward)));
        AlterFields(list);
        list.Done = i == 1 ? 0 : 1;
        list.ComputeCurrentPos();
        add_movelist(std::move(list));
    }
    // an overlay and its animation (OverlaysComeBackAtTheirIdsWithTheirAnimation)
    ScreenOverlayState over;
    AlterFields(over);
    over.ID = OVER_FIRSTFREE + 1;
    over.Flags |= kOver_SpriteShared;
    get_overlays().Set(ScreenOverlay(over), over.ID);
    AnimatedOverlayState anim;
    AlterFields(anim);
    anim.OverlayID = over.ID;
    AddAnimatedOverlay(AnimatedOverlay(anim));
    // the managed pool's objects (TruncatedSaveLeavesTheRunningGameAsItWas)
    const int slot = add_dynamic_sprite(std::make_unique<Bitmap>(8, 8, 32));
    ASSERT_GT(slot, 0);
    ccAddObjectReference(ccGetObjectHandleFromAddress(new ScriptDynamicSprite(slot)));
    ccAddObjectReference(ScriptUserObject::Create(AGS::RTTI::NoType, 8).Handle());
    save("whole.sav", false);
    save("whole_deflate.sav", true);
    room.SetState(nullptr);
}

// The engine's reader of a room file's names (ReadRoomFileScriptNames) reads them from room<N>.crm through the asset
// manager: the objects', hotspots', regions', walkable areas' and walk-behinds' as the room file was written with them
// (WriteRoomData, as the tools write it); a room that the game's files do not have is an error
TEST_F(RoomSaveBlocks, RoomFileNamesAreReadThroughTheAssetManager)
{
    const char *tmp = nullptr;
    for (const char *var : {"TMPDIR", "TEMP", "TMP"})
    {
        tmp = getenv(var);
        if (tmp && *tmp)
            break;
    }
    const String dir =
        Path::ConcatPaths(tmp && *tmp ? tmp : "/tmp",
                          String::FromFormat("ags_room_names_test_%llu",
                                             static_cast<unsigned long long>(
                                                 std::chrono::steady_clock::now().time_since_epoch().count())));
    ASSERT_TRUE(Directory::CreateDirectory(dir)) << dir.GetCStr();
    const String path = Path::ConcatPaths(dir, "room7.crm");

    RoomState named;
    named.Objects.resize(3);
    const SavedRoomNames names = NamesFor(7, named);
    RoomDef room = DefinitionWithNames(names);
    room.HotspotCount = MAX_ROOM_HOTSPOTS;
    room.RegionCount = MAX_ROOM_REGIONS;
    room.WalkAreaCount = MAX_WALK_AREAS;
    room.WalkBehindCount = MAX_WALK_BEHINDS;
    room.BgFrameCount = 1;
    PixelBuffer image(4, 4, kPxFmt_Indexed8);
    std::fill_n(image.GetData(), image.GetDataSize(), uint8_t(0));
    room.BgFrames[0].GraphicBuf = image;
    room.HotspotMaskBuf = image;
    room.RegionMaskBuf = image;
    room.WalkAreaMaskBuf = image;
    room.WalkBehindMaskBuf = image;
    {
        std::unique_ptr<Stream> out = File::CreateFile(path);
        ASSERT_NE(nullptr, out.get()) << path.GetCStr();
        HRoomFileError err = WriteRoomData(&room, nullptr, out.get(), kRoomVersion_Current, "test");
        ASSERT_TRUE(err) << err->FullMessage().GetCStr();
    }

    EngineServices &services = EngineServices::Current();
    std::unique_ptr<AssetManager> was_assets = std::move(services.Assets);
    services.Assets = std::make_unique<AssetManager>();
    EXPECT_EQ(kAssetNoError, services.Assets->AddLibrary(dir));
    RoomDef read;
    HError err = ReadRoomFileScriptNames(7, read);
    EXPECT_TRUE(err) << (err ? "" : err->FullMessage().GetCStr());
    EXPECT_EQ("", JoinLines(DiffFields(names, RoomNamesOf(read))));
    RoomDef missing;
    EXPECT_FALSE(ReadRoomFileScriptNames(8, missing));
    services.Assets = std::move(was_assets);

    File::DeleteFile(path);
    Directory::DeleteDirectory(dir);
}

//=============================================================================
// PLAN.md 5.10, the Run...Interaction dispatch: what a cursor mode runs on a character, a room object, a hotspot and an
// inventory item, pinned per type before one implementation replaces the four. The differences between the types are
// numbered D<n> and the defects found on the way "5.10 defect <n>", as PLAN.md 5.10 lists them.
//=============================================================================

namespace
{

// The name of the script function of an entity's handler: <prefix>_<what>
std::string HandlerName(const std::string &prefix, const char *what)
{
    return prefix + "_" + what;
}

// One kind of entity that a cursor mode interacts with: how a test gives it handlers, and runs or checks its
// interaction for a cursor mode
struct InteractionTarget
{
    const char *Type;
    std::string Prefix;                // of its handlers' names
    int LocationType;                  // what unhandled_event is given
    ScriptEventHandlers *Interactions; // by cursor mode
    ScriptEventsBase *Events;          // the "any click" event among them
    int AnyClickEvent;
    std::function<void(int mode)> Run;
    std::function<bool(int mode)> IsAvailable;

    // The handlers: a function for each cursor mode when with_modes, one for the "any click" event when
    // with_any_click; the others none. A handler named is looked up in the script when it is first asked for.
    void GiveHandlers(bool with_modes, bool with_any_click) const
    {
        const char *const mode_names[kCursorCount] = {"Pointer", "Look", "UseInv", "BadView"};
        std::vector<ScriptEventHandler> handlers;
        for (const char *name : mode_names)
            handlers.emplace_back(with_modes ? String(HandlerName(Prefix, name).c_str()) : String());
        Interactions->SetHandlers(handlers);
        Events->SetHandler(AnyClickEvent, with_any_click ? String(HandlerName(Prefix, "AnyClick").c_str()) : String());
    }

    // The functions that the handlers name, for RecordingScripts
    std::vector<std::string> Functions() const
    {
        std::vector<std::string> names;
        for (const char *name : {"Pointer", "Look", "UseInv", "AnyClick"})
            names.push_back(HandlerName(Prefix, name));
        return names;
    }
};

const int kInteractionObjectCount = 2;

} // namespace

// Fixture: GameEntities whose room has a visited state with kInteractionObjectCount objects, and four entities whose
// handlers are functions of scripts that record what runs (RecordingScripts): character 0 and inventory item 1 in the
// global script, object 1 and hotspot 1 (and region 1's events) in the room script, unhandled_event in the global
// script. The player has item 2 active. AutoUseWalkToPoints is 0, so that a hotspot's interaction does not walk the
// player (which needs a pathfinder) but in the test that says otherwise. The engine globals it touches besides
// GameEntities': the script executor and threads and the import of RecordingScripts, put back by its destruction;
// the room's state is the fixture's own, unbound in TearDown.
class GameInteractions : public GameEntities
{
protected:
    void SetUp() override
    {
        GameEntities::SetUp();
        Game &game = Game::Current();
        Room &room = Room::Current();
        RoomDef &room_def = room;
        room_def.Objects.resize(kInteractionObjectCount);
        for (int i = 0; i < kInteractionObjectCount; ++i)
            room_def.Objects[i].ID = i;
        room.SetState(&_state);
        BindRoomState(room);
        game.Play.AutoUseWalkToPoints = 0;
        game.PlayerChar->ActiveInventory = 2;

        // the script objects are the test's: the fixture's game registers none (RegisterRoomEntities, RegisterInvItems)
        _targets = {
            {"character", "cPerson0", LOCTYPE_CHAR, &game.Characters[0].Interactions, &game.Characters[0].GetEvents(),
             kCharacterEvent_AnyClick, [&game](int mode) { Character_RunInteraction(&game.Characters[0], mode); },
             [&game](int mode) { return Character_IsInteractionAvailable(&game.Characters[0], mode); }},
            {"object", "oThing1", LOCTYPE_OBJ, &room.Objects[1].Interactions, &room.Objects[1].GetEvents(),
             kRoomObjectEvent_AnyClick,
             [](int mode)
             {
                 ScriptObject obj;
                 obj.id = 1;
                 Object_RunInteraction(&obj, mode);
             },
             [](int mode)
             {
                 ScriptObject obj;
                 obj.id = 1;
                 return Object_IsInteractionAvailable(&obj, mode);
             }},
            {"hotspot", "hHotspot1", LOCTYPE_HOTSPOT, &room.Hotspots[1].Interactions, &room.Hotspots[1].GetEvents(),
             kHotspotEvent_AnyClick, [](int mode) { RunHotspotInteraction(1, mode); },
             [](int mode)
             {
                 ScriptHotspot hotspot;
                 hotspot.id = 1;
                 return Hotspot_IsInteractionAvailable(&hotspot, mode);
             }},
            {"inventory item", "iItem1", LOCTYPE_INVITEM, &game.InventoryItems[1].Interactions,
             &game.InventoryItems[1].GetEvents(), kInventoryEvent_AnyClick,
             [](int mode) { RunInventoryInteraction(1, mode); },
             [](int mode)
             {
                 ScriptInvItem item;
                 item.id = 1;
                 return InventoryItem_CheckInteractionAvailable(&item, mode) != 0;
             }},
        };
        std::vector<std::string> global_functions = {"unhandled_event"};
        std::vector<std::string> room_functions;
        for (const InteractionTarget &target : _targets)
        {
            const bool in_room = target.LocationType == LOCTYPE_OBJ || target.LocationType == LOCTYPE_HOTSPOT;
            for (const std::string &name : target.Functions())
                (in_room ? room_functions : global_functions).push_back(name);
        }
        for (const char *event : {"Standing", "WalkOn", "WalkOff"})
            room_functions.push_back(HandlerName("region1", event));
        _scripts = std::make_unique<RecordingScripts>(game, global_functions, room_functions);
    }

    void TearDown() override
    {
        _scripts.reset();
        Game::Current().Play.CheckInteractionOnly = 0;
        Room::Current().SetState(nullptr);
        GameEntities::TearDown();
    }

    // What ran since the last RunWith or CheckWith: the functions, in their order
    std::vector<std::string> Calls() const { return _scripts->Calls(); }

    // Runs the target's interaction for the mode with new handlers (GiveHandlers); returns what ran
    std::vector<std::string> RunWith(const InteractionTarget &target, bool with_modes, bool with_any_click, int mode)
    {
        target.GiveHandlers(with_modes, with_any_click);
        _scripts->ClearCalls();
        target.Run(mode);
        return Calls();
    }

    // Checks the target's interaction for the mode with new handlers (IsInteractionAvailable): no script function
    // runs, and the check-only mode is left
    bool CheckWith(const InteractionTarget &target, bool with_modes, bool with_any_click, int mode)
    {
        target.GiveHandlers(with_modes, with_any_click);
        _scripts->ClearCalls();
        const bool available = target.IsAvailable(mode);
        EXPECT_EQ(0, Game::Current().Play.CheckInteractionOnly);
        EXPECT_TRUE(Calls().empty());
        return available;
    }

    RoomState _state;
    std::vector<InteractionTarget> _targets;
    std::unique_ptr<RecordingScripts> _scripts;
};

// The recording scripts run in the engine as a game's do: a function of the global script by name, with the
// engine's arguments (unhandled_event takes two)
TEST_F(GameInteractions, RecordingScriptsRecordWhatRuns)
{
    ASSERT_TRUE(_scripts->IsReady());
    RuntimeScriptValue params[] = {RuntimeScriptValue().SetInt32(3), RuntimeScriptValue().SetInt32(1)};
    RunScriptFunctionAuto(kScTypeGame, "unhandled_event", 2, params);
    RunScriptFunctionAuto(kScTypeGame, "cPerson0_Look", 0, nullptr);
    RunScriptFunctionAuto(kScTypeRoom, "oThing1_Look", 0, nullptr);
    EXPECT_EQ((std::vector<std::string>{"unhandled_event(3,1)", "cPerson0_Look", "oThing1_Look"}), Calls());
}

// IsInteractionAvailable runs the dispatch in the check-only mode: true when a handler of the mode, or of "any click",
// would run; false for a mode whose cursor has no MCF_EVENT unless "any click" has a handler, and for an invalid mode;
// no script function runs and CheckInteractionOnly is 0 afterwards (CheckWith). The same for the four types.
TEST_F(GameInteractions, CheckOnlyModeFindsTheModeOrAnyClickHandler)
{
    ASSERT_TRUE(_scripts->IsReady());
    for (const InteractionTarget &target : _targets)
    {
        SCOPED_TRACE(target.Type);
        EXPECT_TRUE(CheckWith(target, true, true, kLookCursor));
        EXPECT_TRUE(CheckWith(target, true, false, kLookCursor));
        EXPECT_TRUE(CheckWith(target, false, true, kLookCursor));
        EXPECT_FALSE(CheckWith(target, false, false, kLookCursor));
        // the pointer has no MCF_EVENT: its own handler is not looked at
        EXPECT_FALSE(CheckWith(target, true, false, kPointerCursor));
        EXPECT_TRUE(CheckWith(target, true, true, kPointerCursor));
        EXPECT_TRUE(CheckWith(target, false, true, kPointerCursor));
        // a mode outside the cursors: a warning, nothing found
        EXPECT_FALSE(CheckWith(target, true, true, kCursorCount));
        EXPECT_FALSE(CheckWith(target, true, true, -1));
    }
}

// 5.10 defect 3, pinned as it is: the check-only mode writes game.Play.UsedInventory for a "use inventory" mode
// although nothing runs; another mode leaves it, and so does an invalid one. The same for the four types.
TEST_F(GameInteractions, CheckOnlyModeWritesTheUsedInventory)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    for (const InteractionTarget &target : _targets)
    {
        SCOPED_TRACE(target.Type);
        game.Play.UsedInventory = -5;
        CheckWith(target, true, true, kLookCursor);
        EXPECT_EQ(-5, game.Play.UsedInventory);
        CheckWith(target, true, true, kUseInvCursor);
        EXPECT_EQ(2, game.Play.UsedInventory);
        game.Play.UsedInventory = -5;
        CheckWith(target, true, true, kCursorCount);
        EXPECT_EQ(-5, game.Play.UsedInventory);
    }
}

// A real run: the mode's handler, then the "any click" handler, also after a handled mode; only "any click" when the
// mode has no handler; unhandled_event (the location type, the mode) when neither has one. The same for the four types.
TEST_F(GameInteractions, ModeHandlerThenAnyClickRun)
{
    ASSERT_TRUE(_scripts->IsReady());
    for (const InteractionTarget &target : _targets)
    {
        SCOPED_TRACE(target.Type);
        const std::string look = HandlerName(target.Prefix, "Look");
        const std::string any_click = HandlerName(target.Prefix, "AnyClick");
        EXPECT_EQ((std::vector<std::string>{look, any_click}), RunWith(target, true, true, kLookCursor));
        EXPECT_EQ((std::vector<std::string>{look}), RunWith(target, true, false, kLookCursor));
        EXPECT_EQ((std::vector<std::string>{any_click}), RunWith(target, false, true, kLookCursor));
        const std::string unhandled =
            String::FromFormat("unhandled_event(%d,%d)", target.LocationType, kLookCursor).GetCStr();
        EXPECT_EQ((std::vector<std::string>{unhandled}), RunWith(target, false, false, kLookCursor));
    }
}

// A mode whose cursor has no MCF_EVENT runs only the "any click" handler, never the mode's own, and no unhandled_event
// when there is no "any click" handler; an invalid mode runs nothing. The same for the four types.
TEST_F(GameInteractions, ModeWithoutEventFlagRunsOnlyAnyClick)
{
    ASSERT_TRUE(_scripts->IsReady());
    for (const InteractionTarget &target : _targets)
    {
        SCOPED_TRACE(target.Type);
        const std::string any_click = HandlerName(target.Prefix, "AnyClick");
        EXPECT_EQ((std::vector<std::string>{any_click}), RunWith(target, true, true, kPointerCursor));
        EXPECT_EQ((std::vector<std::string>{}), RunWith(target, true, false, kPointerCursor));
        EXPECT_EQ((std::vector<std::string>{}), RunWith(target, false, false, kPointerCursor));
        EXPECT_EQ((std::vector<std::string>{}), RunWith(target, true, true, kCursorCount));
        EXPECT_EQ((std::vector<std::string>{}), RunWith(target, false, false, -1));
    }
}

// A mode handler that changes the room ends the dispatch: no "any click" after it. The same for the four types.
TEST_F(GameInteractions, RoomChangedByTheModeHandlerSkipsAnyClick)
{
    ASSERT_TRUE(_scripts->IsReady());
    for (const InteractionTarget &target : _targets)
    {
        SCOPED_TRACE(target.Type);
        const std::string look = HandlerName(target.Prefix, "Look");
        const std::string any_click = HandlerName(target.Prefix, "AnyClick");
        _scripts->ChangeRoomIn(look);
        EXPECT_EQ((std::vector<std::string>{look}), RunWith(target, true, true, kLookCursor));
        // a room change in the "any click" handler: it is the last to run anyway
        _scripts->ChangeRoomIn(any_click);
        EXPECT_EQ((std::vector<std::string>{look, any_click}), RunWith(target, true, true, kLookCursor));
    }
}

// A "use inventory" mode whose cursor has MCF_EVENT remembers the player's active item and runs its handler, then the
// "any click" handler; without handlers, unhandled_event gets the mode. The same for the four types.
TEST_F(GameInteractions, UseInventoryModeRemembersTheItem)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    game.MouseCursors[kUseInvCursor].Flags |= MCF_EVENT;
    for (const InteractionTarget &target : _targets)
    {
        SCOPED_TRACE(target.Type);
        game.Play.UsedInventory = -5;
        EXPECT_EQ(
            (std::vector<std::string>{HandlerName(target.Prefix, "UseInv"), HandlerName(target.Prefix, "AnyClick")}),
            RunWith(target, true, true, kUseInvCursor));
        EXPECT_EQ(2, game.Play.UsedInventory);
        const std::string unhandled =
            String::FromFormat("unhandled_event(%d,%d)", target.LocationType, kUseInvCursor).GetCStr();
        EXPECT_EQ((std::vector<std::string>{unhandled}), RunWith(target, false, false, kUseInvCursor));
    }
}

// unhandled_event for hotspot 0 (no hotspot) is given the location type "nothing" (run_unhandled_event)
TEST_F(GameInteractions, HotspotZeroIsNoLocationForUnhandledEvent)
{
    ASSERT_TRUE(_scripts->IsReady());
    RunHotspotInteraction(0, kLookCursor);
    EXPECT_EQ((std::vector<std::string>{
                  String::FromFormat("unhandled_event(%d,%d)", LOCTYPE_NOTHING, kLookCursor).GetCStr()}),
              Calls());
}

// D22: a hotspot walks the player to its walk-to point between remembering the used item and its handlers (not in
// the look mode without OPT_WALKONLOOK, nor without AutoUseWalkToPoints, nor in the walk mode); the other three types
// do not walk. The check-only mode does not walk either.
TEST_F(GameInteractions, HotspotCheckOnlyModeDoesNotWalk)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    Room &room = Room::Current();
    game.Play.AutoUseWalkToPoints = 1;
    room.Hotspots[1].WalkTo = Point(50, 60);
    game.PlayerChar->Room = game.DisplayedRoom;
    const int x = game.PlayerChar->X;
    const int y = game.PlayerChar->Y;
    EXPECT_TRUE(CheckWith(_targets[2], true, true, kPointerCursor));
    EXPECT_FALSE(game.PlayerChar->IsMoving());
    EXPECT_EQ(x, game.PlayerChar->X);
    EXPECT_EQ(y, game.PlayerChar->Y);
}

// D23: RunRegionInteraction runs the region's event of that number and nothing else: no "any click", and no
// unhandled_event when the region has no handler for it
TEST_F(GameInteractions, RegionInteractionRunsItsEventOnly)
{
    ASSERT_TRUE(_scripts->IsReady());
    Room &room = Room::Current();
    room.Regions[1].GetEvents().SetHandler(kRegionEvent_Standing, "region1_Standing");
    room.Regions[1].GetEvents().SetHandler(kRegionEvent_WalkOn, "region1_WalkOn");
    room.Regions[1].GetEvents().SetHandler(kRegionEvent_WalkOff, "");
    RunRegionInteraction(1, kRegionEvent_WalkOn);
    EXPECT_EQ((std::vector<std::string>{"region1_WalkOn"}), Calls());
    _scripts->ClearCalls();
    RunRegionInteraction(1, kRegionEvent_WalkOff);
    EXPECT_EQ((std::vector<std::string>{}), Calls());
}

//=============================================================================
// PLAN.md 5.10, the graphic properties, the view animation, the blocking rectangle and the move of characters, and
// the view animation, the flip and the scale of GUI buttons and GUIs, pinned per type as they are; the room objects'
// are in room_state_test.cpp, the overlays' in overlay_test.cpp
//=============================================================================

namespace
{

// The arguments of Tint (red, green, blue, saturation, luminance) other than the one a case changes
const int kTintArguments[5] = {10, 20, 30, 40, 50};

// Calls tint(red, green, blue, saturation, luminance) with argument arg made value and the others kTintArguments
template <typename Tint>
void TintWithOne(Tint tint, int arg, int value)
{
    int args[5];
    std::copy(std::begin(kTintArguments), std::end(kTintArguments), args);
    args[arg] = value;
    tint(args[0], args[1], args[2], args[3], args[4]);
}

} // namespace

// Character.Tint takes each of its five values in 0..255; a value just outside (-1, 256) makes it ignore the call: a
// warning, no value stored, no flag changed. The same rule for objects and overlays (their tests).
TEST_F(GameEntities, CharacterTintIgnoresAValueOutside0To255)
{
    Character &ch = Game::Current().Characters[0];
    auto tint = [&ch](int r, int g, int b, int s, int l) { Character_Tint(&ch, r, g, b, s, l); };
    for (int arg = 0; arg < 5; ++arg)
    {
        SCOPED_TRACE(testing::Message() << "argument " << arg);
        for (int value : {-1, 256})
        {
            ch.Flags &= ~(CHF_HASTINT | CHF_HASLIGHT);
            ch.TintRed = ch.TintGreen = ch.TintBlue = ch.TintLevel = ch.TintLight = 0;
            TintWithOne(tint, arg, value);
            EXPECT_EQ(0, ch.Flags & (CHF_HASTINT | CHF_HASLIGHT)) << value;
            EXPECT_EQ(0, ch.TintRed + ch.TintGreen + ch.TintBlue + ch.TintLevel + ch.TintLight) << value;
        }
        for (int value : {0, 255})
        {
            ch.Flags &= ~(CHF_HASTINT | CHF_HASLIGHT);
            TintWithOne(tint, arg, value);
            EXPECT_EQ(CHF_HASTINT, ch.Flags & (CHF_HASTINT | CHF_HASLIGHT)) << value;
            const int stored[5] = {ch.TintRed, ch.TintGreen, ch.TintBlue, ch.TintLevel, ch.TintLight};
            EXPECT_EQ(value, stored[arg]);
        }
    }
}

// Character.Tint stores the five values, sets the tint's flag and clears the light's; the getters give the values
// while the tint is on, LightLevel 0
TEST_F(GameEntities, CharacterTintStoresTheValuesAndTakesTheTintFlag)
{
    Character &ch = Game::Current().Characters[0];
    Character_SetLightLevel(&ch, 60);
    Character_Tint(&ch, 1, 2, 3, 4, 5);
    EXPECT_EQ(CHF_HASTINT, ch.Flags & (CHF_HASTINT | CHF_HASLIGHT));
    EXPECT_EQ(1, ch.TintRed);
    EXPECT_EQ(2, ch.TintGreen);
    EXPECT_EQ(3, ch.TintBlue);
    EXPECT_EQ(4, ch.TintLevel);
    EXPECT_EQ(5, ch.TintLight);
    EXPECT_EQ(1, Character_GetTintRed(&ch));
    EXPECT_EQ(2, Character_GetTintGreen(&ch));
    EXPECT_EQ(3, Character_GetTintBlue(&ch));
    EXPECT_EQ(4, Character_GetTintSaturation(&ch));
    EXPECT_EQ(5, Character_GetTintLuminance(&ch));
    EXPECT_EQ(0, Character_GetLightLevel(&ch));
}

// Character.SetLightLevel stores the light in TintLight, sets the light's flag and clears the tint's; the tint's other
// values stay in the character (D16: the overlay zeroes them), and the tint getters give 0
TEST_F(GameEntities, CharacterLightLevelTakesTheLightFlagAndKeepsTheTintValues)
{
    Character &ch = Game::Current().Characters[0];
    Character_Tint(&ch, 1, 2, 3, 4, 5);
    Character_SetLightLevel(&ch, 60);
    EXPECT_EQ(CHF_HASLIGHT, ch.Flags & (CHF_HASTINT | CHF_HASLIGHT));
    EXPECT_EQ(60, ch.TintLight);
    EXPECT_EQ(1, ch.TintRed);
    EXPECT_EQ(2, ch.TintGreen);
    EXPECT_EQ(3, ch.TintBlue);
    EXPECT_EQ(4, ch.TintLevel);
    EXPECT_EQ(60, Character_GetLightLevel(&ch));
    EXPECT_EQ(0, Character_GetTintRed(&ch));
    EXPECT_EQ(0, Character_GetTintGreen(&ch));
    EXPECT_EQ(0, Character_GetTintBlue(&ch));
    EXPECT_EQ(0, Character_GetTintSaturation(&ch));
    EXPECT_EQ(0, Character_GetTintLuminance(&ch));
}

// D15: Character.SetLightLevel clamps to -255..255, as the object, the overlay and the region do
TEST_F(GameEntities, CharacterLightLevelIsClamped)
{
    Character &ch = Game::Current().Characters[0];
    const std::pair<int, int> cases[] = {{-256, -255}, {-255, -255}, {255, 255}, {256, 255}, {300, 255}, {70000, 255}};
    for (const auto &c : cases)
    {
        Character_SetLightLevel(&ch, c.first);
        EXPECT_EQ(c.second, Character_GetLightLevel(&ch)) << c.first;
    }
}

// Character.RemoveTint clears the tint's and the light's flags and keeps the values; on a character without either it
// changes nothing (a warning)
TEST_F(GameEntities, CharacterRemoveTintClearsBothFlags)
{
    Character &ch = Game::Current().Characters[0];
    Character_Tint(&ch, 1, 2, 3, 4, 5);
    Character_RemoveTint(&ch);
    EXPECT_EQ(0, ch.Flags & (CHF_HASTINT | CHF_HASLIGHT));
    EXPECT_EQ(1, ch.TintRed);
    EXPECT_EQ(5, ch.TintLight);
    Character_SetLightLevel(&ch, 60);
    Character_RemoveTint(&ch);
    EXPECT_EQ(0, ch.Flags & (CHF_HASTINT | CHF_HASLIGHT));
    EXPECT_EQ(60, ch.TintLight);
    const int flags = ch.Flags;
    Character_RemoveTint(&ch);
    EXPECT_EQ(flags, ch.Flags);
}

// D17: Character.Scaling is refused without ManualScaling (a warning); with it, it is clamped to 1..32767 with a
// warning. The object's is the same; the overlay and the GUI take any factor, 0 and negatives included.
TEST_F(GameEntities, CharacterScalingNeedsManualScalingAndIsClamped)
{
    Character &ch = Game::Current().Characters[0];
    ch.Flags &= ~CHF_MANUALSCALING;
    ch.Scale = 1.f;
    Character_SetScaling(&ch, 50);
    EXPECT_EQ(100, Character_GetScaling(&ch));
    // Character.ManualScaling is the flag itself (a FlagSetter row)
    ch.Flags |= CHF_MANUALSCALING;
    const std::pair<int, int> cases[] = {{50, 50}, {0, 1}, {1, 1}, {-5, 1}, {32767, 32767}, {32768, 32767}};
    for (const auto &c : cases)
    {
        Character_SetScaling(&ch, c.first);
        EXPECT_EQ(c.second, Character_GetScaling(&ch)) << c.first;
    }
}

// D17: the scale is a factor (GraphicState::Scale), which the script and every size and position read as the nearest
// whole percent (ScalePercent): every percent that an int16 held comes back as itself, the manual range 1 to 32767 and
// the negative ones that an area's scaling can give (its far and near values are int16 percent minus 100)
TEST(EntityScale, EveryWholePercentComesBack)
{
    int wrong = 0, first_wrong = 0;
    for (int percent = INT16_MIN; percent <= INT16_MAX; ++percent)
    {
        if (ScalePercent(ScaleFromPercent(percent)) != percent && wrong++ == 0)
            first_wrong = percent;
    }
    EXPECT_EQ(0, wrong) << "first: " << first_wrong;
    EXPECT_EQ(1.f, ScaleFromPercent(100));
}

// D17: the size of a sprite scaled by a whole percent, through the factor that the entity holds, is the integer formula's
// (truncated, at least 1) for every percent 1 to 1000 and every sprite size 1 to 4096 (a factor multiplied as a float
// would lose a pixel, at 117% of 100 pixels among others)
TEST_F(GameEntities, SpriteScaledByAWholePercentHasTheIntegerSize)
{
    Game &game = Game::Current();
    const std::vector<SpriteInfo> kept = game.SpriteInfos;
    const int size_count = 4096;
    game.SpriteInfos.clear();
    for (int i = 0; i < size_count; ++i)
        game.SpriteInfos.emplace_back(i + 1, size_count - i, 32, 0u);
    int wrong = 0;
    std::string first_wrong;
    for (int percent = 1; percent <= 1000; ++percent)
    {
        const float scale = ScaleFromPercent(percent);
        for (int sprite = 0; sprite < size_count; ++sprite)
        {
            const int w = game.SpriteInfos[sprite].Width, h = game.SpriteInfos[sprite].Height;
            int width = 0, height = 0;
            scale_sprite_size(game, sprite, ScalePercent(scale), &width, &height);
            if ((width != std::max(1, (w * percent) / 100) || height != std::max(1, (h * percent) / 100)) &&
                wrong++ == 0)
                first_wrong = std::to_string(w) + "x" + std::to_string(h) + " at " + std::to_string(percent);
        }
    }
    game.SpriteInfos = kept;
    EXPECT_EQ(0, wrong) << "first: " << first_wrong;
}

// D17: a character's Z is raised by the scale of its offsets (OffsetScale) as the integer formula does, truncated, for
// every whole percent 1 to 1000 and Z from -200 to 200
TEST_F(GameEntities, EffectiveYScalesZByTheWholePercent)
{
    Character ch;
    ch.Y = 500;
    int wrong = 0;
    for (int percent = 1; percent <= 1000; ++percent)
    {
        ch.OffsetScale = ScaleFromPercent(percent);
        for (int z = -200; z <= 200; ++z)
        {
            ch.Z = z;
            if (ch.GetEffectiveY() != 500 - (z * percent) / 100)
                ++wrong;
        }
    }
    EXPECT_EQ(0, wrong);
}

// D7: Character.AudioSpeed below 0 becomes 0, as the object's does
TEST_F(GameEntities, CharacterAudioSpeedBelowZeroIsZero)
{
    Character &ch = Game::Current().Characters[0];
    Character_SetAudioSpeed(&ch, -5);
    EXPECT_EQ(0, ch.AudioSpeed);
    Character_SetAudioSpeed(&ch, 1500);
    EXPECT_EQ(1500, ch.AudioSpeed);
}

// D19: Button.GraphicFlip warns and takes none for a value outside the enum, as Overlay.Flip does
TEST_F(GameEntities, ButtonGraphicFlipOutsideTheEnumIsNone)
{
    GUIButton &btn = Game::Current().GuiButtons[0];
    const std::pair<int, int> cases[] = {
        {kFlip_Vertical, kFlip_Vertical},     {7, kFlip_None}, {kFlip_Both, kFlip_Both}, {4, kFlip_None},
        {kFlip_Horizontal, kFlip_Horizontal}, {-1, kFlip_None}};
    for (const auto &c : cases)
    {
        Button_SetGraphicFlip(&btn, c.first);
        EXPECT_EQ(c.second, Button_GetGraphicFlip(&btn)) << c.first;
    }
}

// D17: a GUI's and a control's scale take any factor, 0 and negatives included
TEST_F(GameEntities, GuiScaleTakesAnyFactor)
{
    ScriptGUI gui = GuiObject(0);
    GUIControl *control = &Game::Current().GuiButtons[0];
    for (float factor : {2.f, 0.f, -1.5f})
    {
        GUI_SetScale(&gui, factor, factor);
        EXPECT_EQ(factor, GUI_GetScaleX(&gui));
        EXPECT_EQ(factor, GUI_GetScaleY(&gui));
        GUIControl_SetScale(control, factor, factor);
        EXPECT_EQ(factor, GUIControl_GetScaleX(control));
        EXPECT_EQ(factor, GUIControl_GetScaleY(control));
    }
}

// The blocking rectangle of a character (D20, D21): centred on X, BlockingWidth wide or, below 1, the character's
// width minus 4 (its Width, else its frame's sprite, else 4); BlockingHeight rows from Y - BlockingHeight / 2, or 6
// rows (Y - 2 to Y + 3) when below 1; moved by BlockingX and BlockingY. The object's has the same rows and is centred
// on X + Width / 2.
TEST_F(GameEntities, CharacterBlockingRectRows)
{
    Game &game = Game::Current();
    Character &ch = game.Characters[0];
    ch.X = 100;
    ch.Y = 50;
    ch.Width = 20;
    struct Case
    {
        const char *What;
        int Width, Height, OffsetX, OffsetY;
        Rect Expected;
    };
    const Case cases[] = {
        {"default", 0, 0, 0, 0, Rect(92, 48, 107, 53)},     {"even height", 0, 10, 0, 0, Rect(92, 45, 107, 54)},
        {"odd height", 0, 11, 0, 0, Rect(92, 45, 107, 55)}, {"even width", 30, 0, 0, 0, Rect(85, 48, 114, 53)},
        {"odd width", 31, 0, 0, 0, Rect(85, 48, 115, 53)},  {"offsets", 0, 0, 3, -2, Rect(95, 46, 110, 51)},
    };
    for (const Case &c : cases)
    {
        ch.BlockingWidth = static_cast<int16_t>(c.Width);
        ch.BlockingHeight = static_cast<int16_t>(c.Height);
        ch.BlockingX = static_cast<int16_t>(c.OffsetX);
        ch.BlockingY = static_cast<int16_t>(c.OffsetY);
        EXPECT_EQ(c.Expected, get_char_blocking_rect(game, 0)) << c.What;
    }
    // no size and no view: a width of 4 (a warning), so the default is 0 wide
    ch.Width = 0;
    ch.View = -1;
    ch.BlockingWidth = 0;
    ch.BlockingHeight = 0;
    ch.BlockingX = 0;
    ch.BlockingY = 0;
    EXPECT_EQ(0, get_char_blocking_rect(game, 0).GetWidth());
}

namespace
{

// The first sprite of the animation view of GameAnimations
const int kFirstSprite = 10;
// The game loops from the start of an animation of loop 0 with no delay of its own to its end: the first frame's
// wait, the step, the second frame's wait, the step that ends it
const int kLoopsToTheEnd = kAnimFrameDelay0 + 1 + kAnimFrameDelay1 + 1;

} // namespace

// Fixture: GameEntities with the animation view of the 5.10 tests (MakeAnimationView, sprites 10 to 12) in place of
// the live framed view; character 0 enabled, in the displayed room, on that view, with a walk speed of 2; the frame
// events of character 0 and button 0 are functions of a global script that records them (RecordingScripts). The
// engine globals it touches besides GameEntities': those of RecordingScripts, put back by its destruction.
class GameAnimations : public GameEntities
{
protected:
    void SetUp() override
    {
        GameEntities::SetUp();
        Game &game = Game::Current();
        MakeAnimationView(game.Views[kFramedView], kFirstSprite);
        Character &ch = game.Characters[0];
        ch.set_enabled(true);
        ch.Room = 0;
        game.DisplayedRoom = 0;
        ch.View = kFramedView;
        ch.Loop = 0;
        ch.Frame = 0;
        ch.WalkSpeedX = 2;
        ch.WalkSpeedY = 2;
        // no half step pending, as StartGame gives it
        ch.FullStepX = INVALID_X;
        ch.GetEvents().SetHandler(kCharacterEvent_OnFrameEvent, "cPerson0_FrameEvent");
        game.GuiButtons[0].GetEvents().SetHandler(kButtonEvent_OnFrameEvent, "button0_FrameEvent");
        _scripts = std::make_unique<RecordingScripts>(
            game, std::vector<std::string>{"cPerson0_FrameEvent", "button0_FrameEvent"}, std::vector<std::string>{});
    }

    void TearDown() override
    {
        _scripts.reset();
        Game::Current().ButtonAnimations.clear();
        GameEntities::TearDown();
    }

    std::vector<std::string> Calls() const { return _scripts->Calls(); }

    // n game loops of the character's animation and move, as update_character_move_and_anim runs them
    static void TickCharacter(int n)
    {
        Game &game = Game::Current();
        for (int i = 0; i < n; ++i)
        {
            int doing_nothing = 1;
            UpdateCharacterMoving(game, &game.Characters[0], doing_nothing);
            UpdateCharacterAnimating(game, &game.Characters[0], doing_nothing);
        }
    }

    // n game loops of the buttons' animations, as GameUpdatePersistentAnimations runs them
    static void TickButtons(int n)
    {
        Game &game = Game::Current();
        for (int t = 0; t < n; ++t)
        {
            for (size_t i = 0; i < game.ButtonAnimations.size(); ++i)
            {
                if (!UpdateAnimatingButton(game, static_cast<int>(i)))
                {
                    StopButtonAnimation(static_cast<int>(i));
                    i--;
                }
            }
        }
    }

    static void AnimateCharacter(int loop, int delay, AnimFlowStyle flow)
    {
        Character_Animate(&Game::Current().Characters[0], loop, delay, flow, 0 /* not blocking */, kAnimDirForward, 0,
                          100);
    }

    static void AnimateButton(int loop, int delay, AnimFlowStyle flow)
    {
        Button_Animate(&Game::Current().GuiButtons[0], kFramedView + 1, loop, delay, flow, 0 /* not blocking */,
                       kAnimDirForward, 0, 100);
    }

    std::unique_ptr<RecordingScripts> _scripts;
};

// The start of a character's animation: the first frame, its wait (the delay plus the frame's, an int: D9, as every
// type's), and the frame's event
TEST_F(GameAnimations, CharacterAnimationStartsOnItsFirstFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    AnimateCharacter(0, 2, kAnimFlow_Once);
    EXPECT_TRUE(ch.IsAnimating());
    EXPECT_EQ(0, ch.Loop);
    EXPECT_EQ(0, ch.Frame);
    EXPECT_EQ(2 + kAnimFrameDelay0, ch.AnimWait);
    EXPECT_EQ((std::vector<std::string>{"cPerson0_FrameEvent(0,0)"}), Calls());
    AnimateCharacter(0, 40000, kAnimFlow_Once);
    EXPECT_EQ(40000 + kAnimFrameDelay0, ch.AnimWait);
}

// A game loop of a character's animation counts the wait down; at 0 the next loop steps to the next frame, sets the
// next wait and runs the frame's event
TEST_F(GameAnimations, CharacterAnimationWaitsThenSteps)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    AnimateCharacter(0, 0, kAnimFlow_Once);
    TickCharacter(kAnimFrameDelay0);
    EXPECT_EQ(0, ch.Frame);
    EXPECT_EQ(0, ch.AnimWait);
    TickCharacter(1);
    EXPECT_EQ(1, ch.Frame);
    EXPECT_EQ(kAnimFrameDelay1, ch.AnimWait);
    EXPECT_EQ((std::vector<std::string>{"cPerson0_FrameEvent(0,0)", "cPerson0_FrameEvent(0,1)"}), Calls());
}

// D1: a character's Once animation ends on its last frame, which Loop and Frame keep
TEST_F(GameAnimations, CharacterAnimationOnceEndsOnTheLastFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    AnimateCharacter(0, 0, kAnimFlow_Once);
    TickCharacter(kLoopsToTheEnd - 1);
    EXPECT_TRUE(ch.IsAnimating());
    TickCharacter(1);
    EXPECT_FALSE(ch.IsAnimating());
    EXPECT_EQ(0, ch.Loop);
    EXPECT_EQ(1, ch.Frame);
    EXPECT_EQ((std::vector<std::string>{"cPerson0_FrameEvent(0,0)", "cPerson0_FrameEvent(0,1)"}), Calls());
}

// D1: a character's OnceAndReset animation ends on its first frame, which is shown (Loop and Frame) and whose event
// runs again (the frame number changed: D2). The object, the button and the overlay show the first frame without its
// event.
TEST_F(GameAnimations, CharacterAnimationOnceAndResetEndsOnTheFirstFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    AnimateCharacter(0, 0, kAnimFlow_OnceAndReset);
    TickCharacter(kLoopsToTheEnd);
    EXPECT_FALSE(ch.IsAnimating());
    EXPECT_EQ(0, ch.Loop);
    EXPECT_EQ(0, ch.Frame);
    EXPECT_EQ(
        (std::vector<std::string>{"cPerson0_FrameEvent(0,0)", "cPerson0_FrameEvent(0,1)", "cPerson0_FrameEvent(0,0)"}),
        Calls());
}

// A character's Repeat animation goes on from the first frame, with its wait and its event
TEST_F(GameAnimations, CharacterAnimationRepeatStartsAgain)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    AnimateCharacter(0, 0, kAnimFlow_Repeat);
    TickCharacter(kLoopsToTheEnd);
    EXPECT_TRUE(ch.IsAnimating());
    EXPECT_EQ(0, ch.Frame);
    EXPECT_EQ(kAnimFrameDelay0, ch.AnimWait);
    EXPECT_EQ(
        (std::vector<std::string>{"cPerson0_FrameEvent(0,0)", "cPerson0_FrameEvent(0,1)", "cPerson0_FrameEvent(0,0)"}),
        Calls());
}

// D2: a character's repeating animation of a one-frame loop runs the frame's event (and asks for its sound) only at the
// start: a step that keeps the frame number does not, for every type
TEST_F(GameAnimations, CharacterOneFrameLoopRunsItsEventOnlyAtTheStart)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    AnimateCharacter(1, 0, kAnimFlow_Repeat);
    TickCharacter(3);
    EXPECT_TRUE(ch.IsAnimating());
    EXPECT_EQ(1, ch.Loop);
    EXPECT_EQ(0, ch.Frame);
    EXPECT_EQ((std::vector<std::string>{"cPerson0_FrameEvent(1,0)"}), Calls());
}

// D2: a step from a one-frame loop into the next loop (RunNextLoop) keeps the frame number 0: the character is on the
// next loop and the frame's event does not run (the rule compares the frame number only)
TEST_F(GameAnimations, CharacterStepIntoTheNextLoopOnTheSameFrameNumberRunsNoEvent)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    auto &first_loop = game.Views[kFramedView].Loops[0];
    first_loop.FrameCount = 1;
    first_loop.Flags = LOOPFLAG_RUNNEXTLOOP;
    Character &ch = game.Characters[0];
    AnimateCharacter(0, 0, kAnimFlow_Once);
    TickCharacter(kAnimFrameDelay0 + 1);
    EXPECT_TRUE(ch.IsAnimating());
    EXPECT_EQ(1, ch.Loop);
    EXPECT_EQ(0, ch.Frame);
    EXPECT_EQ((std::vector<std::string>{"cPerson0_FrameEvent(0,0)"}), Calls());
}

// D6: a disabled character does not animate (a warning) before anything else happens to it, as a disabled object: an
// idling character stays idling, and a bad loop is not checked (no quit)
TEST_F(GameAnimations, CharacterDisabledDoesNotAnimate)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    ch.set_enabled(false);
    AnimateCharacter(0, 0, kAnimFlow_Once);
    EXPECT_FALSE(ch.IsAnimating());
    ch.IdleTimeLeft = -1; // idling
    AnimateCharacter(99 /* no such loop */, 0, kAnimFlow_Once);
    EXPECT_FALSE(ch.IsAnimating());
    EXPECT_TRUE(ch.is_idling());
    EXPECT_EQ(kFramedView, ch.View);
    EXPECT_TRUE(Calls().empty());
}

// D6: a character without a view does not animate (a warning), as an object without one
TEST_F(GameAnimations, CharacterWithoutAViewDoesNotAnimate)
{
    ASSERT_TRUE(_scripts->IsReady());
    Character &ch = Game::Current().Characters[0];
    ch.View = -1;
    AnimateCharacter(0, 0, kAnimFlow_Once);
    EXPECT_FALSE(ch.IsAnimating());
    EXPECT_EQ(-1, ch.View);
    EXPECT_TRUE(Calls().empty());
}

// The start of a button's animation: the first frame and its wait (the delay plus the frame's, an int: D9), the
// frame's event, and the frame's sprite as the normal image with the mouse-over and pushed images 0 (D10)
TEST_F(GameAnimations, ButtonAnimationStartsOnItsFirstFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    GUIButton &btn = game.GuiButtons[0];
    btn.SetMouseOverImage(7);
    btn.SetPushedImage(8);
    AnimateButton(0, 2, kAnimFlow_Once);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    EXPECT_EQ(0, game.ButtonAnimations[0].Loop);
    EXPECT_EQ(0, game.ButtonAnimations[0].Frame);
    EXPECT_EQ(2 + kAnimFrameDelay0, game.ButtonAnimations[0].Wait);
    EXPECT_EQ(kFramedView + 1, Button_GetAnimView(&btn));
    EXPECT_EQ(0, Button_GetAnimLoop(&btn));
    EXPECT_EQ(0, Button_GetAnimFrame(&btn));
    EXPECT_EQ(kFirstSprite, btn.GetNormalImage());
    EXPECT_EQ(0, btn.GetMouseOverImage());
    EXPECT_EQ(0, btn.GetPushedImage());
    EXPECT_EQ((std::vector<std::string>{"button0_FrameEvent(0,0)"}), Calls());
    // an animation of a button that animates replaces it
    AnimateButton(0, 40000, kAnimFlow_Once);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    EXPECT_EQ(40000 + kAnimFrameDelay0, game.ButtonAnimations[0].Wait);
}

// D9: a button's animation wait is an int at every frame too
TEST_F(GameAnimations, ButtonAnimationWaitHoldsAnInt)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    AnimateButton(0, 40000, kAnimFlow_Once);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    game.ButtonAnimations[0].Wait = 0;
    TickButtons(1);
    EXPECT_EQ(1, game.ButtonAnimations[0].Frame);
    EXPECT_EQ(40000 + kAnimFrameDelay1, game.ButtonAnimations[0].Wait);
}

// A game loop of a button's animation counts the wait down; at 0 the next loop steps to the next frame, sets the next
// wait, runs the frame's event and shows the frame
TEST_F(GameAnimations, ButtonAnimationWaitsThenSteps)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    AnimateButton(0, 0, kAnimFlow_Once);
    TickButtons(kAnimFrameDelay0);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    EXPECT_EQ(0, game.ButtonAnimations[0].Frame);
    EXPECT_EQ(0, game.ButtonAnimations[0].Wait);
    TickButtons(1);
    EXPECT_EQ(1, game.ButtonAnimations[0].Frame);
    EXPECT_EQ(kAnimFrameDelay1, game.ButtonAnimations[0].Wait);
    EXPECT_EQ(kFirstSprite + 1, game.GuiButtons[0].GetNormalImage());
    EXPECT_EQ((std::vector<std::string>{"button0_FrameEvent(0,0)", "button0_FrameEvent(0,1)"}), Calls());
}

// D1: at the end of a button's Once animation its record goes: View, Loop and Frame read 0, and the button keeps the
// last frame's sprite as its normal image (D10)
TEST_F(GameAnimations, ButtonAnimationOnceEndsOnTheLastFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    GUIButton &btn = game.GuiButtons[0];
    AnimateButton(0, 0, kAnimFlow_Once);
    TickButtons(kLoopsToTheEnd - 1);
    EXPECT_EQ(1u, game.ButtonAnimations.size());
    TickButtons(1);
    EXPECT_TRUE(game.ButtonAnimations.empty());
    EXPECT_EQ(0, Button_GetAnimView(&btn));
    EXPECT_EQ(0, Button_GetAnimLoop(&btn));
    EXPECT_EQ(0, Button_GetAnimFrame(&btn));
    EXPECT_EQ(kFirstSprite + 1, btn.GetNormalImage());
    EXPECT_EQ((std::vector<std::string>{"button0_FrameEvent(0,0)", "button0_FrameEvent(0,1)"}), Calls());
}

// D1: a button's OnceAndReset animation ends on its first frame, which is shown, as a character's and an object's; its
// record goes as at the end of Once (View, Loop and Frame read 0), and no event runs at the end
TEST_F(GameAnimations, ButtonAnimationOnceAndResetEndsOnTheFirstFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    GUIButton &btn = game.GuiButtons[0];
    AnimateButton(0, 0, kAnimFlow_OnceAndReset);
    TickButtons(kLoopsToTheEnd);
    EXPECT_TRUE(game.ButtonAnimations.empty());
    EXPECT_EQ(0, Button_GetAnimView(&btn));
    EXPECT_EQ(0, Button_GetAnimFrame(&btn));
    EXPECT_EQ(kFirstSprite, btn.GetNormalImage());
    EXPECT_EQ(0, btn.GetMouseOverImage());
    EXPECT_EQ(0, btn.GetPushedImage());
    EXPECT_EQ((std::vector<std::string>{"button0_FrameEvent(0,0)", "button0_FrameEvent(0,1)"}), Calls());
}

// A button's Repeat animation goes on from the first frame, with its wait, its event and its sprite
TEST_F(GameAnimations, ButtonAnimationRepeatStartsAgain)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    AnimateButton(0, 0, kAnimFlow_Repeat);
    TickButtons(kLoopsToTheEnd);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    EXPECT_EQ(0, game.ButtonAnimations[0].Frame);
    EXPECT_EQ(kAnimFrameDelay0, game.ButtonAnimations[0].Wait);
    EXPECT_EQ(kFirstSprite, game.GuiButtons[0].GetNormalImage());
    EXPECT_EQ(
        (std::vector<std::string>{"button0_FrameEvent(0,0)", "button0_FrameEvent(0,1)", "button0_FrameEvent(0,0)"}),
        Calls());
}

// D2: a button's repeating animation of a one-frame loop runs the frame's event (and asks for its sound) only at the
// start, as a character's
TEST_F(GameAnimations, ButtonOneFrameLoopRunsItsEventOnlyAtTheStart)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    AnimateButton(1, 0, kAnimFlow_Repeat);
    TickButtons(3);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    EXPECT_EQ(0, game.ButtonAnimations[0].Frame);
    EXPECT_EQ((std::vector<std::string>{"button0_FrameEvent(1,0)"}), Calls());
}

// D2: a step from a one-frame loop into the next loop (RunNextLoop) keeps the frame number 0: the button shows the
// next loop's frame and its event does not run, as for a character
TEST_F(GameAnimations, ButtonStepIntoTheNextLoopOnTheSameFrameNumberRunsNoEvent)
{
    ASSERT_TRUE(_scripts->IsReady());
    Game &game = Game::Current();
    auto &first_loop = game.Views[kFramedView].Loops[0];
    first_loop.FrameCount = 1;
    first_loop.Flags = LOOPFLAG_RUNNEXTLOOP;
    AnimateButton(0, 0, kAnimFlow_Once);
    TickButtons(kAnimFrameDelay0 + 1);
    ASSERT_EQ(1u, game.ButtonAnimations.size());
    EXPECT_EQ(1, game.ButtonAnimations[0].Loop);
    EXPECT_EQ(0, game.ButtonAnimations[0].Frame);
    EXPECT_EQ(kFirstSprite + 2, game.GuiButtons[0].GetNormalImage());
    EXPECT_EQ((std::vector<std::string>{"button0_FrameEvent(0,0)"}), Calls());
}

// D12: a character's move along a path starts on the path's first point forwards and on its last point backwards; the
// first game loop steps from there (a walk speed of 2)
TEST_F(GameAnimations, CharacterPathMoveStartsOnItsFirstPoint)
{
    Character &ch = Game::Current().Characters[0];
    const std::vector<Point> path = {{10, 20}, {20, 20}};
    move_character(&ch, path, false /* no walk animation */, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    EXPECT_TRUE(ch.IsMoving());
    EXPECT_EQ(Point(10, 20), Point(ch.X, ch.Y));
    EXPECT_EQ(20, Character_GetDestinationX(&ch));
    TickCharacter(1);
    EXPECT_EQ(Point(12, 20), Point(ch.X, ch.Y));
    move_character(&ch, path, false, RunPathParams(kAnimFlow_Once, kAnimDirBackward));
    EXPECT_TRUE(ch.IsMoving());
    EXPECT_EQ(Point(20, 20), Point(ch.X, ch.Y));
    TickCharacter(1);
    EXPECT_EQ(Point(18, 20), Point(ch.X, ch.Y));
}

// A character's move runs to the path's end; then the move list and the script's MotionPath are released
TEST_F(GameAnimations, CharacterPathMoveEndsAndReleasesItsList)
{
    Game &game = Game::Current();
    Character &ch = game.Characters[0];
    move_character(&ch, {{10, 20}, {20, 20}}, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    ASSERT_NE(nullptr, Character_GetMotionPath(&ch));
    EXPECT_GT(ch.MoveListHandle, 0);
    EXPECT_EQ(1, MoveListsInUse());
    TickCharacter(4);
    EXPECT_TRUE(ch.IsMoving());
    TickCharacter(1);
    EXPECT_FALSE(ch.IsMoving());
    EXPECT_EQ(Point(20, 20), Point(ch.X, ch.Y));
    EXPECT_EQ(MoveState::kNoMoveList, ch.MoveListID);
    EXPECT_EQ(0, ch.MoveListHandle);
    EXPECT_EQ(0, MoveListsInUse());
}

// D13: a path of one point or of two equal points, or a destination where the character stands, stops a move in
// progress (the character on the path's point), as an object's
TEST_F(GameAnimations, CharacterDegeneratePathStopsTheMove)
{
    Game &game = Game::Current();
    Character &ch = game.Characters[0];
    const std::vector<Point> moving = {{10, 20}, {20, 20}};
    const std::vector<std::vector<Point>> degenerate = {{{15, 25}}, {{15, 25}, {15, 25}}};
    for (const std::vector<Point> &path : degenerate)
    {
        move_character(&ch, moving, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
        TickCharacter(1);
        ASSERT_TRUE(ch.IsMoving());
        move_character(&ch, path, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
        EXPECT_FALSE(ch.IsMoving()) << path.size();
        EXPECT_EQ(Point(15, 25), Point(ch.X, ch.Y)) << path.size();
        EXPECT_EQ(0, MoveListsInUse()) << path.size();
    }
    move_character(&ch, moving, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    TickCharacter(1);
    ASSERT_TRUE(ch.IsMoving());
    move_character(&ch, ch.X, ch.Y, true /* ignore walls */, false);
    EXPECT_FALSE(ch.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(ch.X, ch.Y));
}

// D14: a second move during a move stops the first (its list is released) and starts on the new path
TEST_F(GameAnimations, CharacterSecondMoveReplacesTheFirst)
{
    Game &game = Game::Current();
    Character &ch = game.Characters[0];
    move_character(&ch, {{10, 20}, {20, 20}}, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    TickCharacter(1);
    move_character(&ch, {{30, 40}, {40, 40}}, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    EXPECT_TRUE(ch.IsMoving());
    EXPECT_EQ(Point(30, 40), Point(ch.X, ch.Y));
    EXPECT_EQ(40, Character_GetDestinationX(&ch));
    EXPECT_EQ(1, MoveListsInUse());
}

// Character.StopMoving ends a move where the character is, and releases the list
TEST_F(GameAnimations, CharacterStopMovingStopsWhereItIs)
{
    Game &game = Game::Current();
    Character &ch = game.Characters[0];
    move_character(&ch, {{10, 20}, {20, 20}}, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    TickCharacter(1);
    Character_StopMoving(&ch);
    EXPECT_FALSE(ch.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(ch.X, ch.Y));
    EXPECT_EQ(0, MoveListsInUse());
}

// D13: Character.MovePath with no path (null, or an array that does not resolve to points) warns and stops a move in
// progress, as Object.MovePath does
TEST_F(GameAnimations, CharacterMovePathWithoutAPathStopsTheMove)
{
    Character &ch = Game::Current().Characters[0];
    move_character(&ch, {{10, 20}, {20, 20}}, false, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    TickCharacter(1);
    ASSERT_TRUE(ch.IsMoving());
    Character_MovePath(&ch, nullptr, 0 /* not blocking */, kAnimFlow_Once, kAnimDirForward);
    EXPECT_FALSE(ch.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(ch.X, ch.Y));
}
