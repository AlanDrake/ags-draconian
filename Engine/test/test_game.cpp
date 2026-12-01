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
#include "test_game.h"

#include <algorithm>
#include <iterator>

#include "game/audio_clip_type_def.h"
#include "game/character_def.h"
#include "game/customproperties.h"
#include "game/dialog_def.h"
#include "game/game.h"
#include "game/game_init.h"
#include "game/inventory_item_def.h"
#include "game/script.h"
#include "game/view_def.h"
#include "game/world/move_list.h"
#include "gui/guibutton.h"
#include "gui/guiinv.h"
#include "gui/guilabel.h"
#include "gui/guilistbox.h"
#include "gui/guimain.h"
#include "gui/guislider.h"
#include "gui/guitextbox.h"
#include "platform/base/engine_services.h"
#include "script/cc_internal.h"
#include "script/runtimescript.h"
#include "script/script_runtime.h"
#include "script/systemimports.h"
#include "util/string.h"
#include "util/string_types.h"

using namespace AGS::Common;

namespace AGS
{
namespace Engine
{
namespace TestGame
{

void MakeDefinition(GameDef &def)
{
    def.CharacterCount = kCharacterCount;
    def.Characters.clear();
    def.Characters.resize(kCharacterCount);
    for (int i = 0; i < kCharacterCount; ++i)
    {
        def.Characters[i].ScriptName = String::FromFormat("cPerson%d", i);
        def.Characters[i].Name = String::FromFormat("Person %d", i);
        def.Characters[i].View = -1; // engine_init_game_settings precaches a view: that needs a graphics driver
    }
    def.PlayerCharacterID = 1;

    def.InventoryItemCount = kItemCount;
    def.InventoryItems.clear();
    def.InventoryItems.resize(kItemCount);
    const FrameAlignment item_aligns[kItemCount] = {kAlignNone, kAlignBottomRight, kAlignMiddleCenter};
    for (int i = 0; i < kItemCount; ++i)
    {
        auto &item = def.InventoryItems[i];
        item.Name = String::FromFormat("Item %d", i);
        item.Sprite = 20 + i;
        item.CursorSprite = 40 + i;
        item.CursorHotspotX = 3 + i;
        item.CursorHotspotY = 5 + i;
        item.CursorHotspotAlignment = item_aligns[i];
    }

    def.MouseCursorCount = kCursorCount;
    def.MouseCursors.clear();
    def.MouseCursors.resize(kCursorCount);
    const CursorRole roles[kCursorCount] = {kCursorRole_Pointer, kCursorRole_Look, kCursorRole_UseInv,
                                            kCursorRole_None};
    const short views[kCursorCount] = {-1, kEmptyView, -1, -1};
    for (int i = 0; i < kCursorCount; ++i)
    {
        auto &cur = def.MouseCursors[i];
        cur.Role = roles[i];
        cur.Sprite = 30 + i;
        cur.HotspotX = static_cast<short>(1 + i);
        cur.HotspotY = static_cast<short>(2 + i);
        cur.View = views[i];
        cur.AnimationDelay = 5 + i;
        cur.Flags = static_cast<uint8_t>(MCF_STANDARD | (i == kLookCursor ? MCF_EVENT : 0));
    }

    MakeViews(def);

    def.DialogCount = kDialogCount;
    def.Dialogs.clear();
    def.Dialogs.resize(kDialogCount);
    for (int d = 0; d < kDialogCount; ++d)
    {
        def.Dialogs[d].ScriptName = String::FromFormat("dTopic%d", d);
        def.Dialogs[d].Options.resize(kOptionCount);
        for (int o = 0; o < kOptionCount; ++o)
            def.Dialogs[d].Options[o].Text = String::FromFormat("Dialog %d option %d", d, o);
        // the first option on, the second off, the third on and not said when chosen; in the second dialog the
        // first option was chosen already
        def.Dialogs[d].Options[0].Flags = DFLG_ON | (d == 1 ? DFLG_HASBEENCHOSEN : 0);
        def.Dialogs[d].Options[2].Flags = DFLG_ON | DFLG_NOREPEAT;
    }

    def.AudioClipTypes.clear();
    def.AudioClipTypes.resize(kAudioTypeCount);
    for (int i = 0; i < kAudioTypeCount; ++i)
    {
        auto &type = def.AudioClipTypes[i];
        type.ID = i;
        type.ReservedChannels = 1;
        type.VolumeReductionWhileSpeechPlaying = 20 + i;
        type.CrossfadeSpeed = 10 + i;
    }
    def.AudioClips.clear();
    def.AudioClips.resize(kAudioClipCount);
    for (int i = 0; i < kAudioClipCount; ++i)
    {
        auto &clip = def.AudioClips[i];
        clip.ID = i; // the loader makes a clip's id its index (GameLoader.AudioClipIdIsItsIndex)
        clip.FileName = String::FromFormat("clip%d.ogg", i);
        clip.Type = static_cast<uint8_t>(i);
    }

    std::fill(std::begin(def.Options), std::end(def.Options), 0);
    def.Options[OPT_DEBUGMODE] = 1;
    def.Options[OPT_PORTRAITSIDE] = 1;
    def.Options[OPT_DIALOGNUMBERED] = 1;
    def.Options[OPT_GLOBALTALKANIMSPD] = 5;
    def.Options[OPT_LIPSYNCTEXT] = 1;
    def.DialogBulletSprite = 14;
    def.InventoryCursorHotspotSprite = 17;
    def.InventoryCursorHotspotColor = 0x00112233;
    def.InventoryCursorHotspotCrossColor = 0x00445566;
    def.DefaultLipSyncFrame = 4;

    def.SpriteInfos.clear();
    def.SpriteInfos.resize(100);
    def.SpriteInfos[kCursorSprite] = SpriteInfo(kCursorSpriteWidth, kCursorSpriteHeight, 32, 0u);
    def.ResolveStandardModes();

    MakeGuis(def);
    MakeCustomProperties(def);
}

void MakeGuis(GameDef &def)
{
    def.GuiCount = kGuiCount;
    def.Guis.clear();
    def.Guis.resize(kGuiCount);
    def.GuiButtons.clear();
    def.GuiButtons.resize(kGuiCount);
    def.GuiLabels.clear();
    def.GuiLabels.resize(kGuiCount);
    def.GuiInvWindows.clear();
    def.GuiInvWindows.resize(kGuiCount);
    def.GuiSliders.clear();
    def.GuiSliders.resize(kGuiCount);
    def.GuiTextBoxes.clear();
    def.GuiTextBoxes.resize(kGuiCount);
    def.GuiListBoxes.clear();
    def.GuiListBoxes.resize(kGuiCount);
    for (int g = 0; g < kGuiCount; ++g)
    {
        def.Guis[g].SetID(g);
        for (GUIControlType type : kControlTypes)
            def.Guis[g].AddControl(type, g, nullptr);
        def.Guis[g].SetX(GuiValue(g, kGuiX));
        def.GuiButtons[g].SetTextColor(GuiValue(g, kButtonTextColor));
        def.GuiLabels[g].SetTextColor(GuiValue(g, kLabelTextColor));
        def.GuiInvWindows[g].SetItemWidth(GuiValue(g, kInvWindowItemWidth));
        def.GuiListBoxes[g].SetSelectedBgColor(GuiValue(g, kListBoxSelectedBgColor));
        def.GuiSliders[g].SetMaxValue(GuiValue(g, kSliderMax));
        def.GuiTextBoxes[g].SetTextColor(GuiValue(g, kTextBoxTextColor));
    }
}

void MakeCustomProperties(GameDef &def)
{
    def.CustomPropertySchema.clear();
    PropertyDesc number;
    number.Name = kNumberProperty;
    number.Type = kPropertyInteger;
    number.DefaultValue = String::FromFormat("%d", kNumberDefault);
    def.CustomPropertySchema[number.Name] = number;
    PropertyDesc text;
    text.Name = kTextProperty;
    text.Type = kPropertyString;
    text.DefaultValue = kTextDefault;
    def.CustomPropertySchema[text.Name] = text;

    auto give_values = [](StringIMap &values)
    {
        values.clear();
        values[kNumberProperty] = String::FromFormat("%d", kNumberOfElement1);
        values[kTextProperty] = kTextOfElement1;
    };
    for (auto &element : def.Characters)
        element.Properties.clear();
    for (auto &element : def.InventoryItems)
        element.Properties.clear();
    for (auto &element : def.Dialogs)
        element.Properties.clear();
    for (auto &element : def.AudioClips)
        element.Properties.clear();
    give_values(def.Characters[1].Properties);
    give_values(def.InventoryItems[1].Properties);
    give_values(def.Dialogs[1].Properties);
    give_values(def.AudioClips[1].Properties);
    give_values(def.Guis[1].MutableRecord<GUIObjectDef>().Properties);
    for (GUIControlType type : kControlTypes)
        give_values(ControlOf(def, type, 1)->MutableRecord<GUIObjectDef>().Properties);
}

void MakeViews(GameDef &def)
{
    def.ViewCount = kViewCount;
    def.Views.clear();
    def.Views.resize(kViewCount);
    def.Views[kFramedView].Initialize(kLoopCount);
    for (int loop = 0; loop < kLoopCount; ++loop)
    {
        def.Views[kFramedView].Loops[loop].Initialize(kFrameCount);
        for (int frame = 0; frame < kFrameCount; ++frame)
        {
            const int n = loop * kFrameCount + frame;
            auto &vf = def.Views[kFramedView].Loops[loop].Frames[frame];
            vf.Sprite = FramePic(n);
            vf.OffsetX = static_cast<int16_t>(FrameXOffset(n));
            vf.OffsetY = static_cast<int16_t>(FrameYOffset(n));
            vf.Delay = static_cast<int16_t>(FrameSpeed(n));
            vf.Flags = FrameFlags(n);
            vf.LinkedAudio = FrameSound(n);
            vf.EventName = String::FromFormat("step%d", n);
        }
    }
    // the first loop runs into the second: an animation of the two loops is one sequence
    def.Views[kFramedView].Loops[0].Flags = LOOPFLAG_RUNNEXTLOOP;
    def.Views[kEmptyView].Initialize(1);
    def.Views[kEmptyView].Loops[0].Initialize(0);
}

void MakeAnimationView(ViewDef &view, int first_sprite)
{
    view.Initialize(2);
    view.Loops[0].Initialize(2);
    view.Loops[1].Initialize(1);
    const int delays[] = {kAnimFrameDelay0, kAnimFrameDelay1, 0};
    int n = 0;
    for (int loop = 0; loop < 2; ++loop)
    {
        for (ViewFrameDef &frame : view.Loops[loop].Frames)
        {
            frame = ViewFrameDef();
            frame.Sprite = first_sprite + n;
            frame.Delay = static_cast<int16_t>(delays[n]);
            frame.LinkedAudio = -1;
            frame.EventName = String::FromFormat("frame%d", n);
            ++n;
        }
    }
}

int MoveListsInUse()
{
    int count = 0;
    for (uint32_t i = 1; i < get_movelists().size(); ++i)
        count += get_movelist(i) != nullptr;
    return count;
}

HError StartWholeGame(Game &game)
{
    const bool clip_controls = GUI::Options.ClipControls;
    const int gui_color_depth = GUI::Context.GameColorDepth;
    GUI::Options.ClipControls = true;
    GUI::Context.GameColorDepth = 32;
    HError err = HError::None();
    {
        CurrentGameScope scope(game);
        err = StartGame(game, EngineServices::Current().Config, false);
    }
    GUI::Context.GameColorDepth = gui_color_depth;
    GUI::Options.ClipControls = clip_controls;
    return err;
}

EmptyScripts::EmptyScripts(Game &for_game) : _game(for_game), _wasExecutor(std::move(scriptExecutor))
{
    scriptExecutor = std::make_unique<ScriptExecutor>();
    _script.scriptname = "GlobalScript.asc";
    _game.Scripts.Global = RuntimeScript::Create(&_script);
}

EmptyScripts::~EmptyScripts()
{
    _game.Scripts.Global.reset();
    scriptExecutor = std::move(_wasExecutor);
}

bool EmptyScripts::IsReady() const
{
    return _game.Scripts.Global != nullptr;
}

namespace
{

const char *const kRecordImport = "TestRecordCall^3";
const char *const kUnhandledEvent = "unhandled_event";
const char *const kFrameEventSuffix = "_FrameEvent";

// The two parameters that a recording function passes on, by their index, and the number of parameters it declares:
// unhandled_event's two (the location type, the mode); a view frame event's loop and frame (its parameters are the
// object, the view, the loop, the frame and the event's name: RunViewFrameEvent); none for the others
struct RecordedArguments
{
    int First = -1;
    int Second = -1;
    int Declared = 0;
};

RecordedArguments RecordedArgumentsOf(const std::string &name)
{
    if (name == kUnhandledEvent)
        return {0, 1, 2};
    const std::string suffix = kFrameEventSuffix;
    if (name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
        return {2, 3, 5};
    return {};
}

// Assembles a script of the recording functions names[first] to names[first + count - 1]: function i calls the import
// (index 0 of the script's imports) as TestRecordCall(i, a, b), a and b the parameters that RecordedArgumentsOf names,
// else 0. Each function starts with SCMD_THISBASE as the compiler writes one, and calls the import with the
// instructions the compiler writes for a call (ScriptBytecodeCalls).
void AssembleRecording(ccScript &script, const char *script_name, const std::vector<std::string> &names, size_t first,
                       size_t count)
{
    script = ccScript();
    script.scriptname = script_name;
    script.imports = {kRecordImport};
    for (size_t i = first; i < first + count; ++i)
    {
        const int32_t start = static_cast<int32_t>(script.code.size());
        const RecordedArguments args = RecordedArgumentsOf(names[i]);
        std::vector<int32_t> &code = script.code;
        code.insert(code.end(), {SCMD_THISBASE, start});
        // the import's arguments are pushed from the last: b, a, the index; parameter n of the function lies 8 + 4 * n
        // bytes below the stack's top, over the return address
        for (const int param : {args.Second, args.First})
        {
            if (param >= 0)
                code.insert(code.end(), {SCMD_LOADSPOFFS, 8 + 4 * param, SCMD_MEMREAD, SREG_AX});
            else
                code.insert(code.end(), {SCMD_LITTOREG, SREG_AX, 0});
            code.insert(code.end(), {SCMD_PUSHREAL, SREG_AX});
        }
        code.insert(code.end(), {SCMD_LITTOREG, SREG_AX, static_cast<int32_t>(i), SCMD_PUSHREAL, SREG_AX,
                                 SCMD_NUMFUNCARGS, 3, SCMD_LITTOREG, SREG_AX, 0});
        script.fixups.push_back(static_cast<int32_t>(code.size()) - 1);
        script.fixuptypes.push_back(FIXUP_IMPORT);
        code.insert(code.end(), {SCMD_CALLEXT, SREG_AX, SCMD_SUBREALSTACK, 3, SCMD_LITTOREG, SREG_AX, 0, SCMD_RET});
        script.exports.emplace_back(String::FromFormat("%s$%d", names[i].c_str(), args.Declared).GetCStr());
        script.export_addr.push_back((EXPORT_FUNCTION << 24) | start);
    }
    script.sectionNames.emplace_back(script_name);
    script.sectionOffsets.push_back(0);
}

// A script of the recording functions, linked with the import
PRuntimeScript LinkRecording(const ccScript &compiled)
{
    std::shared_ptr<RuntimeScript> script = RuntimeScript::Create(&compiled);
    if (!script || !script->ResolveImports(simp))
        return nullptr;
    return script;
}

} // namespace

RecordingScripts *RecordingScripts::_current = nullptr;

RecordingScripts::RecordingScripts(Game &for_game, const std::vector<std::string> &global_functions,
                                   const std::vector<std::string> &room_functions)
    : _game(for_game),
      _wasExecutor(std::move(scriptExecutor))
{
    _names = global_functions;
    _names.insert(_names.end(), room_functions.begin(), room_functions.end());
    InitScriptExec();
    ccAddExternalStaticFunction(kRecordImport, Record);
    _current = this;
    Room &room = Room::Current();
    _wasGlobal = std::move(_game.Scripts.Global);
    _wasRoomScript = std::move(room.Script);
    AssembleRecording(_globalScript, "GlobalScript.asc", _names, 0, global_functions.size());
    AssembleRecording(_roomScript, "room1.asc", _names, global_functions.size(), room_functions.size());
    _game.Scripts.Global = LinkRecording(_globalScript);
    room.Script = LinkRecording(_roomScript);
}

RecordingScripts::~RecordingScripts()
{
    _game.Scripts.Global = std::move(_wasGlobal);
    Room::Current().Script = std::move(_wasRoomScript);
    _current = nullptr;
    ccRemoveExternalSymbol(kRecordImport);
    ShutdownScriptExec();
    scriptExecutor = std::move(_wasExecutor);
}

bool RecordingScripts::IsReady() const
{
    return _game.Scripts.Global != nullptr && Room::Current().Script != nullptr;
}

RuntimeScriptValue RecordingScripts::Record(const RuntimeScriptValue *params, int32_t param_count)
{
    RecordingScripts *scripts = _current;
    if (!scripts || param_count < 3 || params[0].IValue < 0 ||
        static_cast<size_t>(params[0].IValue) >= scripts->_names.size())
        return RuntimeScriptValue().SetInt32(0);
    const std::string &name = scripts->_names[static_cast<size_t>(params[0].IValue)];
    if (RecordedArgumentsOf(name).Declared > 0)
        scripts->_calls.emplace_back(
            String::FromFormat("%s(%d,%d)", name.c_str(), params[1].IValue, params[2].IValue).GetCStr());
    else
        scripts->_calls.push_back(name);
    if (name == scripts->_roomChangingFunction)
        EngineServices::Current().RoomChangeCount++;
    return RuntimeScriptValue().SetInt32(0);
}

} // namespace TestGame
} // namespace Engine
} // namespace AGS
