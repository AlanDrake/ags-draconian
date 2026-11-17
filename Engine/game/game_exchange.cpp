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
// Game::ExchangeContents: the contents of two games started from one definition change places, member by member, so
// that the running Game object holds the other game's play-through while every address that the script system, the
// plugins, the graphics driver and Allegro hold into it stays valid (C4; RUNTIME-SPLIT.md 8, "What ExchangeContents
// does with each member").
//
// The caller rebuilds what the process derived from the game that was running, which this file does not touch: the
// draw and texture caches (the objects' and the GUIs' textures, the room's background, the camera draw data, the
// sprite notification map SpriteNotifyMap and the textures of the dynamic sprites' slots), the graphics driver's
// palette contents (it keeps the address of Game::Palette) and Allegro's colour map contents (color_map), GUI::Context's
// values, the audio channels, the mouse cursor's graphic, the window title, the room's script exports and entity
// names in the script system, the pathfinder and the walk-behind columns.
//
//=============================================================================
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <iterator>
#include <utility>
#include <vector>

#include "game/audio/audio_clip.h"
#include "game/audio_clip_type_def.h"
#include "game/dialog/dialog.h"
#include "game/dynobj/script_shader.h"
#include "game/event.h"
#include "game/game_context.h"
#include "game/mouse_cursor_def.h"
#include "game/render/overlay.h"
#include "game/script.h"
#include "game/ui/animating_gui_button.h"
#include "game/video/video.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "game/world/move_list.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "gfx/bitmap.h"
#include "gfx/sprite_cache.h"
#include "gui/guibutton.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "gui/guilistbox.h"
#include "gui/guimain.h"
#include "gui/guislider.h"
#include "gui/guitextbox.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/managed_object_pool.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// Exchanges the elements of two lists of one length (two games of one definition) one by one: each element keeps its
// address, which the managed pool, the script system or a plugin holds
template <typename T>
void SwapElements(std::vector<T> &a, std::vector<T> &b)
{
    assert(a.size() == b.size());
    const size_t count = std::min(a.size(), b.size());
    for (size_t i = 0; i < count; ++i)
        std::swap(a[i], b[i]);
}

// The same for each list of a list of lists
template <typename T>
void SwapNestedElements(std::vector<std::vector<T>> &a, std::vector<std::vector<T>> &b)
{
    assert(a.size() == b.size());
    const size_t count = std::min(a.size(), b.size());
    for (size_t i = 0; i < count; ++i)
        SwapElements(a[i], b[i]);
}

// Exchanges the overlays of two games: the pool's storage changes hands, the overlays are neither moved nor destroyed
// (a destroyed one frees its dynamic sprite)
void SwapOverlays(OverlayState &a, OverlayState &b)
{
    a.ByID.Swap(b.ByID);
    a.Animations.swap(b.Animations);
    a.AnimationOfOverlay.swap(b.AnimationOfOverlay);
    std::swap(a.FreeAnimationIDs, b.FreeAnimationIDs);
}

// Exchanges two colour maps in place: 64 KB, which a temporary copy would take on the stack
void SwapColorMaps(COLOR_MAP &a, COLOR_MAP &b)
{
    unsigned char *data_a = &a.data[0][0];
    unsigned char *data_b = &b.data[0][0];
    std::swap_ranges(data_a, data_a + sizeof(a.data), data_b);
}

// A pointer to an element of one game's characters made the pointer to the same element of the other's
Character *SameCharacterIn(Character *ch, std::vector<Character> &from, std::vector<Character> &to)
{
    if (!ch)
        return nullptr;
    const ptrdiff_t index = ch - from.data();
    assert(index >= 0 && static_cast<size_t>(index) < to.size());
    return &to[static_cast<size_t>(index)];
}

// Calls bind(the object in a, the object at the same place in b) for every static script object that the managed pool
// registers by its address in a Game (StartGameEntities, and the managers' Unserialize): the characters, the GUIs'
// controls of the six lists, the audio clips, and the script objects of the dialogs, inventory items, GUIs, audio
// channels and room entities. The manager of the inventory items registers a static object of its own for an item
// that the game does not have (CCInventory's dummy), which is no game's and needs nothing. Each object is given by the
// address the pool registers it at: a GUI control by its GUIControl part, which is what GUIMain::GetControl returns
// and RegisterGuiControls registers, whatever bases the control's class has.
template <typename Bind>
void ForEachStaticObjectPair(Game &a, Game &b, Bind bind)
{
    auto pairs = [&bind](auto &list_a, auto &list_b)
    {
        assert(std::size(list_a) == std::size(list_b));
        const size_t count = std::min(std::size(list_a), std::size(list_b));
        for (size_t i = 0; i < count; ++i)
            bind(&list_a[i], &list_b[i]);
    };
    auto control_pairs = [&bind](auto &list_a, auto &list_b)
    {
        assert(list_a.size() == list_b.size());
        const size_t count = std::min(list_a.size(), list_b.size());
        for (size_t i = 0; i < count; ++i)
            bind(static_cast<GUIControl *>(&list_a[i]), static_cast<GUIControl *>(&list_b[i]));
    };
    pairs(a.Characters, b.Characters);
    pairs(a.ScDialogs, b.ScDialogs);
    pairs(a.ScInvItems, b.ScInvItems);
    pairs(a.ScGuis, b.ScGuis);
    control_pairs(a.GuiButtons, b.GuiButtons);
    control_pairs(a.GuiInvWindows, b.GuiInvWindows);
    control_pairs(a.GuiLabels, b.GuiLabels);
    control_pairs(a.GuiListBoxes, b.GuiListBoxes);
    control_pairs(a.GuiSliders, b.GuiSliders);
    control_pairs(a.GuiTextBoxes, b.GuiTextBoxes);
    pairs(a.AudioClips, b.AudioClips);
    pairs(a.ScAudioChannels, b.ScAudioChannels);
    pairs(a.ScHotspots, b.ScHotspots);
    pairs(a.ScObjects, b.ScObjects);
    pairs(a.ScRegions, b.ScRegions);
    pairs(a.ScWalkableAreas, b.ScWalkableAreas);
    pairs(a.ScWalkBehinds, b.ScWalkBehinds);
}

// Makes a pool that holds the objects of the game 'from' hold them at their places in the game 'to': each static
// Whether a pool registers an object anywhere inside the lists of a game's static script objects (an element's
// address, or one inside an element)
[[maybe_unused]] bool PoolHasObjectIn(const ManagedObjectPool &objects, Game &game)
{
    bool found = false;
    auto in_list = [&objects, &found](auto &list)
    {
        if (found || std::size(list) == 0)
            return;
        const auto *begin = reinterpret_cast<const char *>(&list[0]);
        found = objects.HasObjectInRange(begin, begin + sizeof(list[0]) * std::size(list));
    };
    in_list(game.Characters);
    in_list(game.ScDialogs);
    in_list(game.ScInvItems);
    in_list(game.ScGuis);
    in_list(game.GuiButtons);
    in_list(game.GuiInvWindows);
    in_list(game.GuiLabels);
    in_list(game.GuiListBoxes);
    in_list(game.GuiSliders);
    in_list(game.GuiTextBoxes);
    in_list(game.AudioClips);
    in_list(game.ScAudioChannels);
    in_list(game.ScHotspots);
    in_list(game.ScObjects);
    in_list(game.ScRegions);
    in_list(game.ScWalkableAreas);
    in_list(game.ScWalkBehinds);
    return found;
}

// Makes a pool that holds the objects of the game 'from' hold them at their places in the game 'to': each static
// object registered at its address in 'from' is registered at the same object's address in 'to', with its handle; an
// object that the pool does not have is skipped. Afterwards the pool registers nothing inside the static objects of
// 'from' (asserted: a rebind that missed, because the pool registered an object at another address than the one given,
// would leave the handle on the other game's object).
void RebindPool(ManagedObjectPool &objects, Game &from, Game &to)
{
    ForEachStaticObjectPair(from, to,
                            [&objects](void *in_from, void *in_to) { objects.RebindAddress(in_from, in_to); });
    assert(!PoolHasObjectIn(objects, from));
}

// The pointers of a game into its own objects, which the exchange brought from the other game: the player character,
// the character of the Sierra-style speech, the GUIs' controls
void FixUpOwnPointers(Game &game, Game &other)
{
    const bool has_player =
        (game.PlayerCharacterID >= 0) && (static_cast<size_t>(game.PlayerCharacterID) < game.Characters.size());
    game.PlayerChar = has_player ? &game.Characters[game.PlayerCharacterID] : nullptr;
    game.Speech.FaceTalkChar = SameCharacterIn(game.Speech.FaceTalkChar, other.Characters, game.Characters);
    // linked again, not rebuilt (GUI::RebuildGUI): each GUI and control keeps the derived values it came with
    GUIRefCollection control_refs(game.GuiButtons, game.GuiInvWindows, game.GuiLabels, game.GuiListBoxes,
                                  game.GuiSliders, game.GuiTextBoxes);
    for (GUIMain &gui : game.Guis)
    {
        HError err = gui.RebuildArray(control_refs);
        assert(err); // the GUIs referred to these lists in the game they came from, which has the same lengths
        (void)err;
    }
}

// The scripts' global data: the running game's, in its script instances, goes to the other game's image, and the
// other game's into the instances (its compiled data if the other game is new). Only the game that has the instances,
// the engine's, has any; a game without them (a test's) has none to exchange.
void ExchangeScriptData(Game &running, Game &other)
{
    if (!running.Scripts.Global)
        return;
    ScriptDataImage running_data = CaptureScriptData(running.Scripts);
    ApplyScriptData(running.Scripts, other.ScriptData, running.Def());
    other.ScriptData = std::move(running_data);
}

// The first group of Game::ExchangeContents, the values: the member's own address is what others hold (the scripts
// import &Play, the graphics driver keeps the palette's address), so its contents change places, not its storage
void SwapValues(Game &game, Game &other)
{
    std::swap(game.Play, other.Play);
    std::swap(game.Viewports, other.Viewports);
    std::swap(game.RoomChange, other.RoomChange);
    std::swap(game.Speech, other.Speech); // FaceTalkChar is fixed up after (FixUpOwnPointers)
    std::swap(game.TextLayout, other.TextLayout);
    std::swap(game.Cursor, other.Cursor);
    std::swap(game.BuiltinDialogs, other.BuiltinDialogs);
    std::swap(game.Events, other.Events);
    std::swap(game.DynamicSurfaces, other.DynamicSurfaces);
    game.SavedViewportBitmap.swap(other.SavedViewportBitmap);
    std::swap(game.Options, other.Options);
    std::swap(game.PlayerCharacterID, other.PlayerCharacterID);
    std::swap(game.DialogBulletSprite, other.DialogBulletSprite);
    std::swap(game.InventoryCursorHotspotSprite, other.InventoryCursorHotspotSprite);
    std::swap(game.InventoryCursorHotspotColor, other.InventoryCursorHotspotColor);
    std::swap(game.InventoryCursorHotspotCrossColor, other.InventoryCursorHotspotCrossColor);
    std::swap(game.DefaultLipSyncFrame, other.DefaultLipSyncFrame);
    std::swap(game.ScPlayerCharPtr, other.ScPlayerCharPtr); // a handle, which goes with the pool's contents
    std::swap(game.CharLowestYp, other.CharLowestYp);
    std::swap(game.ObjLowestYp, other.ObjLowestYp);
    std::swap(game.DisplayedRoom, other.DisplayedRoom);
    std::swap(game.FramesPerSecond, other.FramesPerSecond);
    std::swap(game.Paused, other.Paused);
    std::swap(game.IfacePopped, other.IfacePopped);
    std::swap(game.MouseOnIface, other.MouseOnIface);
    // the speech being lip-synced; the lines themselves (Lines, NumLines) are the voice pack's and stay
    std::swap(game.LipSync.LoopsPerCharacter, other.LipSync.LoopsPerCharacter);
    std::swap(game.LipSync.CurLine, other.LipSync.CurLine);
    std::swap(game.LipSync.CurLinePhoneme, other.LipSync.CurLinePhoneme);
    std::swap(game.Palette, other.Palette);
    SwapColorMaps(game.MainColTable, other.MainColTable);
    // the handles of the drawing surfaces on dynamic sprites, which go with the pool's contents and the sprites
    game.DynamicSpriteSurfaces.swap(other.DynamicSpriteSurfaces);
}

// The second group of Game::ExchangeContents, the lists by definition index and the lists of handles: element by
// element, as the pool, the script system and plugins hold the elements' addresses (the script imports
// &Handles.Characters[i] and the arrays' data). Both games were started from one definition, which gives the lengths.
void SwapListElements(Game &game, Game &other)
{
    SwapElements(game.Characters, other.Characters);
    SwapElements(game.InventoryItems, other.InventoryItems);
    SwapElements(game.MouseCursors, other.MouseCursors);
    SwapElements(game.AudioClips, other.AudioClips);
    SwapElements(game.AudioClipTypes, other.AudioClipTypes);
    SwapElements(game.Views, other.Views);
    SwapElements(game.Dialogs, other.Dialogs);
    SwapElements(game.Guis, other.Guis); // their pointers to the controls are linked again after (FixUpOwnPointers)
    SwapElements(game.GuiButtons, other.GuiButtons);
    SwapElements(game.GuiInvWindows, other.GuiInvWindows);
    SwapElements(game.GuiLabels, other.GuiLabels);
    SwapElements(game.GuiListBoxes, other.GuiListBoxes);
    SwapElements(game.GuiSliders, other.GuiSliders);
    SwapElements(game.GuiTextBoxes, other.GuiTextBoxes);
    SwapElements(game.Handles.Characters, other.Handles.Characters);
    SwapElements(game.Handles.Objects, other.Handles.Objects);
    SwapElements(game.Handles.Guis, other.Handles.Guis);
    SwapElements(game.Handles.Hotspots, other.Handles.Hotspots);
    SwapElements(game.Handles.Regions, other.Handles.Regions);
    SwapElements(game.Handles.WalkableAreas, other.Handles.WalkableAreas);
    SwapElements(game.Handles.WalkBehinds, other.Handles.WalkBehinds);
    SwapElements(game.Handles.InvItems, other.Handles.InvItems);
    SwapElements(game.Handles.Dialogs, other.Handles.Dialogs);
    SwapNestedElements(game.Handles.GuiControls, other.Handles.GuiControls);
    SwapElements(game.Handles.AudioClips, other.Handles.AudioClips);
    // not sized by the definition, and nobody holds their elements' addresses
    game.Handles.Joysticks.swap(other.Handles.Joysticks);
    game.Handles.TouchPointers.swap(other.Handles.TouchPointers);
}

// The third group of Game::ExchangeContents, the contents swapped: the objects that others point at keep their
// addresses and change owner. The room states (the rooms' State and Objects point into them, and the rooms change
// owner too), the overlays, the move lists, the button animations, the script shaders' numbers, the video controls;
// the state structs behind a reference member are exchanged by their contents, the references being bound to them.
void SwapOwnedContents(Game &game, Game &other)
{
    std::swap(game.RoomStates, other.RoomStates);
    SwapOverlays(game.Overlays, other.Overlays);
    std::swap(game.MoveLists, other.MoveLists);
    game.ButtonAnimations.swap(other.ButtonAnimations);
    std::swap(game.ShaderRegistry, other.ShaderRegistry);
    std::swap(game.Videos, other.Videos);
}

} // namespace

void Game::ExchangeContents(Game &other)
{
    assert(this == _current && &other != this);
    assert(_def == other._def);

    SwapValues(*this, other);
    SwapListElements(*this, other);
    SwapOwnedContents(*this, other);
    // The sprites: the tables and the sets of dynamic sprites change owner. The sprite file's sprites' infos are the
    // cache's, written into the table that was attached (now the other game's): carried over into this one, which the
    // cache is given again with this game's dynamic sprites (SetDynamicSprites marks the set's slots and frees the
    // others' marks).
    SpriteInfos.swap(other.SpriteInfos);
    DynamicSprites.Swap(other.DynamicSprites);
    SpriteCache &sprites = EngineServices::Current().Sprites;
    if (sprites.GetSpriteInfos() == &SpriteInfos)
    {
        sprites.CopyAssetInfos(other.SpriteInfos, SpriteInfos);
        sprites.SetDynamicSprites(&DynamicSprites);
    }

    // The rooms by pointer: no address into a room is promised across a room change, and Room::Current() is this
    // game's
    _room.swap(other._room);
    Room::SetCurrent(_room.get());

    // The pools: the current game's is pool, the other's parked; each then holds the objects that came with the
    // contents, at the addresses of the game that now has them
    pool.Swap(*other._parkedPool);
    RebindPool(pool, other, *this);
    RebindPool(*other._parkedPool, *this, other);

    FixUpOwnPointers(*this, other);
    FixUpOwnPointers(other, *this);

    ExchangeScriptData(*this, other);

    // Not exchanged:
    // - _def: one definition for both (asserted above); LoadedDataVersion, GameChannelCount, CompatGameChannelCount:
    //   the definition's and the engine's, the same in both (NewOnSameDefinition gives a new game the loaded version)
    // - Scripts: the script instances are the linked program, whose addresses the script system holds; their data
    //   is exchanged above. ScriptData: the image is the other game's alone (the running game's data is in Scripts).
    // - ScSystem, ScMouse: the process's, registered with the script system by address (a game aside's are not used)
    // - the lip-sync lines of LipSyncState (Lines, NumLines): the voice pack's, read at the engine's start (a game
    //   aside has none)
    // - ScDialogs, ScInvItems, ScGuis, ScHotspots, ScObjects, ScRegions, ScWalkableAreas, ScWalkBehinds,
    //   ScAudioChannels: a script object holds its id alone, equal in both games; the pools are rebound to them
    // - _scripts, _scriptData, _overlays, _moveLists, _shaderRegistry, _videos: the owners of the state structs behind
    //   the reference members, whose contents are exchanged above; _parkedPool: exchanged by contents above
}

// Every member of Game is in one group of ExchangeContents above. The size is the Windows x64 Release build's (MSVC,
// the standard library without iterator debugging): one compiler and one library, so that the number is one.
#if defined(_MSC_VER) && defined(_WIN64) && defined(NDEBUG)
static_assert(sizeof(Game) == 75552, "Game has changed: place the new member in one of the groups of "
                                     "Game::ExchangeContents (game_exchange.cpp), then update this size");
#endif
