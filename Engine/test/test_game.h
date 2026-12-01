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
// The game that the engine's tests and the save reader's fuzz target make by
// hand: its definition (MakeDefinition: of each entity two or more, with values
// of their own), its start as a new game starts (StartWholeGame), an empty
// global script (EmptyScripts), and scripts whose functions record that they
// ran (RecordingScripts). No game file is read.
//
//=============================================================================
#pragma once

#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "game/game_context.h"
#include "game/game_def.h"
#include "game/view_def.h"
#include "game/world/room_context.h"
#include "gfx/gfx_def.h"
#include "gui/guicontrol.h"
#include "gui/guidefines.h"
#include "script/cc_script.h"
#include "script/runtimescriptvalue.h"
#include "script/scriptexecutor.h"
#include "util/error.h"

namespace AGS
{
namespace Engine
{
// Inline: a test file that says "using namespace AGS::Engine" names these without a using-directive of its own
inline namespace TestGame
{

const int kCharacterCount = 3;
const int kItemCount = 3;
// The cursors: a pointer, a look cursor with a mode view, the "use inventory" cursor, and one whose view number in the
// game file was past the game's views, which the loader made none (GameLoader.CursorViewPastTheViewsBecomesNone)
const int kPointerCursor = 0;
const int kLookCursor = 1;
const int kUseInvCursor = 2;
const int kBadViewCursor = 3;
const int kCursorCount = 4;
// The views: one with two loops of two frames, one with a loop without frames (the cursors' mode view)
const int kFramedView = 0;
const int kEmptyView = 1;
const int kViewCount = 2;
const int kLoopCount = 2;
const int kFrameCount = 2;
const int kDialogCount = 2;
const int kOptionCount = 3;
const int kAudioTypeCount = 3;
const int kAudioClipCount = 3;
// A sprite that has a size in the sprite table, for the inventory cursor's hotspot alignment
const int kCursorSprite = 77;
const int kCursorSpriteWidth = 20;
const int kCursorSpriteHeight = 30;
// The GUIs: each has one control of each of the six types; GUI g's control of a type has the per-type id g, so the
// controls of GUI 1 are its controls 0 to 5 and the elements 1 of the six control lists
const int kGuiCount = 2;
const Common::GUIControlType kControlTypes[] = {Common::kGUIButton, Common::kGUILabel,   Common::kGUIInvWindow,
                                                Common::kGUISlider, Common::kGUITextBox, Common::kGUIListBox};
// The fields that the GUI tests give values of their own: one of the GUI and one of each type of control, all saved
enum GuiField
{
    kGuiX,
    kButtonTextColor,
    kLabelTextColor,
    kInvWindowItemWidth,
    kListBoxSelectedBgColor,
    kSliderMax,
    kTextBoxTextColor
};
// The custom properties of the game's schema: a number and a text, with their defaults. The definition gives element 1
// of every kind values of its own and the other elements none.
const char *const kNumberProperty = "Weight";
const char *const kTextProperty = "Color";
const int kNumberDefault = 7;
const char *const kTextDefault = "grey";
const int kNumberOfElement1 = 11;
const char *const kTextOfElement1 = "red";

// The value that MakeDefinition gives a field of view frame n (0 to 3: the loop's index times the frame count, plus
// the frame's index); different for every frame and every field
inline int FramePic(int n)
{
    return 100 + n;
}
inline int FrameXOffset(int n)
{
    return 1 + n;
}
inline int FrameYOffset(int n)
{
    return 10 + n;
}
inline int FrameSpeed(int n)
{
    return 20 + n;
}
inline Common::SpriteTransformFlags FrameFlags(int n)
{
    return (n % 2) == 0 ? Common::kSprTf_None : Common::kSprTf_FlipX;
}
inline int FrameSound(int n)
{
    return n < kAudioClipCount ? n : -1;
}

// Element i of the game's list of controls of that type: through a Game the live list, through a GameDef (Game::Def())
// the definition's
template <typename G>
auto ControlOf(G &game, Common::GUIControlType type, int i)
    -> std::conditional_t<std::is_const_v<G>, const Common::GUIControl *, Common::GUIControl *>
{
    switch (type)
    {
    case Common::kGUIButton: return &game.GuiButtons[i];
    case Common::kGUILabel: return &game.GuiLabels[i];
    case Common::kGUIInvWindow: return &game.GuiInvWindows[i];
    case Common::kGUISlider: return &game.GuiSliders[i];
    case Common::kGUITextBox: return &game.GuiTextBoxes[i];
    case Common::kGUIListBox: return &game.GuiListBoxes[i];
    default: return nullptr;
    }
}

// The value of a field of GuiField in GUI g or in its control of the field's type: base, plus ten times the field,
// plus g. MakeGuis gives the definitions the values of base 10.
inline int GuiValue(int g, int field, int base = 10)
{
    return base + 10 * field + g;
}

// The game's definition (or another one, to compare with): of each entity two or more, with values of their own
void MakeDefinition(GameDef &def);
// The GUIs of MakeDefinition, as the loader reads them: each GUI's references to its controls in the six control
// lists (kGuiCount, kControlTypes), not linked to them (StartGame links the live copies, GUI::RebuildGUI); and in
// GUI g and its controls the values GuiValue(g, field) of the fields of GuiField
void MakeGuis(GameDef &def);
// The custom property schema of MakeDefinition (kNumberProperty, kTextProperty) and the definition's values of
// every kind of entity: element 1 has values of its own, the others none
void MakeCustomProperties(GameDef &def);
// The views of MakeDefinition: in the framed view, frame n of FramePic(n)... with an event name "step<n>"
void MakeViews(GameDef &def);

// The view animation of the tests that pin it per type (PLAN.md 5.10), the same for every type: loop 0 of two frames,
// of sprites first_sprite and first_sprite + 1 and delays kAnimFrameDelay0 and kAnimFrameDelay1, and loop 1 of one
// frame, of sprite first_sprite + 2 and delay 0; every frame without a sound and with an event name. The view's loops
// are replaced.
const int kAnimFrameDelay0 = 3;
const int kAnimFrameDelay1 = 5;
void MakeAnimationView(ViewDef &view, int first_sprite);
// The number of the current game's move lists in use (get_movelist finds them), for the tests of the moves
int MoveListsInUse();

// Starts a game as a new game starts (StartGame), made the current one for the time of it: the current game (the
// caller empties the pool first) or a game aside, the current game staying the current one. The GUIs' controls are
// clipped to their rectangles, so that no font or sprite is measured, and GUI::Context's color depth is set
// (StartGameValues reads it, as FinishStart sets it); both are put back.
Common::HError StartWholeGame(Game &game);

// A script executor and an empty global script of their own, while a test runs a function that runs the script
// event "on_event": the event finds no handler. The engine's executor is put back after.
class EmptyScripts
{
public:
    explicit EmptyScripts(Game &for_game);
    ~EmptyScripts();

    EmptyScripts(const EmptyScripts &) = delete;
    EmptyScripts &operator=(const EmptyScripts &) = delete;

    bool IsReady() const;

private:
    Game &_game;
    std::unique_ptr<ScriptExecutor> _wasExecutor;
    ccScript _script;
};

// A global script and a room script whose functions record that they ran, for the tests of which script functions the
// engine runs and in what order. One exported function for each name given, which calls the test's import
// "TestRecordCall^3" with its own index; "unhandled_event" also gives its two arguments (the location type and the
// cursor mode), and a name ending in "_FrameEvent" (a view frame's event) the loop and the frame it is given.
// Assembled by hand: the programs that link this file have no script compiler. Installed as the game's
// global script and the current room's script, with the script executor and the script threads that a game's start
// makes (InitScriptExec): run_event_script runs them through RunScriptFunction as in a game. The destructor puts the
// executor and the two scripts back, drops the threads (no test program has them otherwise), and removes the import.
class RecordingScripts
{
public:
    RecordingScripts(Game &for_game, const std::vector<std::string> &global_functions,
                     const std::vector<std::string> &room_functions);
    ~RecordingScripts();

    RecordingScripts(const RecordingScripts &) = delete;
    RecordingScripts &operator=(const RecordingScripts &) = delete;

    bool IsReady() const;
    // The functions that ran since the start or the last ClearCalls, in their order: the name, or
    // "unhandled_event(<what>,<mode>)", "<name>_FrameEvent(<loop>,<frame>)"
    const std::vector<std::string> &Calls() const { return _calls; }
    void ClearCalls() { _calls.clear(); }
    // The function that, each time it runs, counts a room change (EngineServices::RoomChangeCount) as a script that
    // changed the room does: what runs after it in the same event is skipped
    void ChangeRoomIn(const std::string &function) { _roomChangingFunction = function; }

private:
    static RuntimeScriptValue Record(const RuntimeScriptValue *params, int32_t param_count);

    // The instance whose scripts run: the import is a plain function
    static RecordingScripts *_current;

    Game &_game;
    std::vector<std::string> _names; // the global script's functions, then the room script's
    std::vector<std::string> _calls;
    std::string _roomChangingFunction;
    std::unique_ptr<ScriptExecutor> _wasExecutor;
    PRuntimeScript _wasGlobal;
    PRuntimeScript _wasRoomScript;
    ccScript _globalScript;
    ccScript _roomScript;
};

} // namespace TestGame
} // namespace Engine
} // namespace AGS
