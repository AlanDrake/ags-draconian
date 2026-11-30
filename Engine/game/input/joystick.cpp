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
#include "game/input/joystick.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "SDL_gamecontroller.h"
#include "SDL_hints.h"
#include "SDL_joystick.h"
#include "SDL_version.h"
#include "debug/debug_log.h"
#include "game/game_context.h"
#include "game/game_struct_defines.h"
#include "game/lib/string.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/math.h"
#include "util/time_util.h"

using namespace AGS::Common;
using namespace AGS::Engine;

bool is_default_gamepad_skip_button_pressed(eAGSGamepad_Button button)
{
    return (button == eAGSGamepad_ButtonA) || (button == eAGSGamepad_ButtonB) || (button == eAGSGamepad_ButtonX) ||
           (button == eAGSGamepad_ButtonY);
}

// clamps to -1.0 to 1.0, taking into account a dead-zone from 0.0
float gamepad_clamp_val(float val, float dead_zone)
{
    dead_zone = std::max(dead_zone, 0.01f); // ignore negative values, but force minimal deadzone

    if (val < 0.0f)
    {
        val = val < -dead_zone ? val : 0.0f;
    }
    else
    {
        val = val > dead_zone ? val : 0.0f;
    }

    if (val < -0.99f)
        return -1.0f;
    if (val > 0.99f)
        return 1.0f;

    return val;
}

float axis_to_float_with_deadzone(int axis_val_int, float dead_zone)
{
    float axis_val =
        axis_val_int < 0 ? static_cast<float>(axis_val_int) / 32768.0f : static_cast<float>(axis_val_int) / 32767.0f;
    return gamepad_clamp_val(axis_val, dead_zone);
}

SDL_GameControllerAxis Gamepad_Axis_AGStoSDL(eAGSGamepad_Axis ags_axis)
{
    switch (ags_axis)
    {
    case eAGSGamepad_AxisInvalid: return SDL_CONTROLLER_AXIS_INVALID;
    case eAGSGamepad_AxisLeftX: return SDL_CONTROLLER_AXIS_LEFTX;
    case eAGSGamepad_AxisLeftY: return SDL_CONTROLLER_AXIS_LEFTY;
    case eAGSGamepad_AxisRightX: return SDL_CONTROLLER_AXIS_RIGHTX;
    case eAGSGamepad_AxisRightY: return SDL_CONTROLLER_AXIS_RIGHTY;
    case eAGSGamepad_AxisTriggerLeft: return SDL_CONTROLLER_AXIS_TRIGGERLEFT;
    case eAGSGamepad_AxisTriggerRight: return SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    }
    return SDL_CONTROLLER_AXIS_INVALID;
}

SDL_GameControllerButton Gamepad_Button_AGStoSDL(eAGSGamepad_Button ags_button)
{
    switch (ags_button)
    {
    case eAGSGamepad_ButtonInvalid: return SDL_CONTROLLER_BUTTON_INVALID;
    case eAGSGamepad_ButtonA: return SDL_CONTROLLER_BUTTON_A;
    case eAGSGamepad_ButtonB: return SDL_CONTROLLER_BUTTON_B;
    case eAGSGamepad_ButtonX: return SDL_CONTROLLER_BUTTON_X;
    case eAGSGamepad_ButtonY: return SDL_CONTROLLER_BUTTON_Y;
    case eAGSGamepad_ButtonBack: return SDL_CONTROLLER_BUTTON_BACK;
    case eAGSGamepad_ButtonGuide: return SDL_CONTROLLER_BUTTON_GUIDE;
    case eAGSGamepad_ButtonStart: return SDL_CONTROLLER_BUTTON_START;
    case eAGSGamepad_ButtonLeftStick: return SDL_CONTROLLER_BUTTON_LEFTSTICK;
    case eAGSGamepad_ButtonRightStick: return SDL_CONTROLLER_BUTTON_RIGHTSTICK;
    case eAGSGamepad_ButtonLeftShoulder: return SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
    case eAGSGamepad_ButtonRightShoulder: return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
    case eAGSGamepad_ButtonDpadUp: return SDL_CONTROLLER_BUTTON_DPAD_UP;
    case eAGSGamepad_ButtonDpadDown: return SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    case eAGSGamepad_ButtonDpadLeft: return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    case eAGSGamepad_ButtonDpadRight: return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    }
    return SDL_CONTROLLER_BUTTON_INVALID;
}

eAGSGamepad_Button Gamepad_Button_SDLtoAGS(SDL_GameControllerButton sdl_button)
{
    switch (sdl_button)
    {
    case SDL_CONTROLLER_BUTTON_INVALID: return eAGSGamepad_ButtonInvalid;
    case SDL_CONTROLLER_BUTTON_A: return eAGSGamepad_ButtonA;
    case SDL_CONTROLLER_BUTTON_B: return eAGSGamepad_ButtonB;
    case SDL_CONTROLLER_BUTTON_X: return eAGSGamepad_ButtonX;
    case SDL_CONTROLLER_BUTTON_Y: return eAGSGamepad_ButtonY;
    case SDL_CONTROLLER_BUTTON_BACK: return eAGSGamepad_ButtonBack;
    case SDL_CONTROLLER_BUTTON_GUIDE: return eAGSGamepad_ButtonGuide;
    case SDL_CONTROLLER_BUTTON_START: return eAGSGamepad_ButtonStart;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return eAGSGamepad_ButtonLeftStick;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return eAGSGamepad_ButtonRightStick;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return eAGSGamepad_ButtonLeftShoulder;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return eAGSGamepad_ButtonRightShoulder;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return eAGSGamepad_ButtonDpadUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return eAGSGamepad_ButtonDpadDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return eAGSGamepad_ButtonDpadLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return eAGSGamepad_ButtonDpadRight;
    }
    return eAGSGamepad_ButtonInvalid;
}

// A connected joystick; the handle of its script object is the current game's, at the same index
// (Game::Handles.Joysticks)
struct JoystickImpl
{
    SDL_GameController *sdlGameController = nullptr;
    SDL_Joystick *sdlJoystick = nullptr;
    SDL_JoystickID sdlJoystickID = -1;
    int ButtonCount = 0;
    RumbleRequest Rumble;
};

std::vector<JoystickImpl> _joysticks;

// A strength of Joystick.Rumble as SDL takes it
static uint16_t RumbleStrength(float strength)
{
    const float clamped = std::isnan(strength) ? 0.0f : Math::Clamp(strength, 0.0f, 1.0f);
    return static_cast<uint16_t>(std::lround(clamped * 0xFFFF));
}

// A strength of a keep-alive command: a step off, away from the end of the range; a motor that is off stays off
static uint16_t NudgedStrength(uint16_t strength)
{
    if (strength == 0)
        return 0;
    return (strength >= 0x8000) ? (strength - RumbleRequest::kKeepAliveStep)
                                : (strength + RumbleRequest::kKeepAliveStep);
}

void RumbleRequest::Request(float low, float high, int duration_ms, int64_t now_ms, bool is_skipping)
{
    const uint16_t new_low = RumbleStrength(low);
    const uint16_t new_high = RumbleStrength(high);
    // The same strengths again (a script that asks on every loop) only move the end: the keep-alive goes on as it was,
    // and the next command has the strengths of the last, which SDL takes as a new end without asking the device
    if ((new_low != Low) || (new_high != High))
    {
        IsNudged = false;
        KeepAliveMs = now_ms + kKeepAliveMs;
    }
    Low = new_low;
    High = new_high;
    if (!IsActive() || (duration_ms < 0) || (is_skipping && (duration_ms > 0)))
    {
        Stop();
        return;
    }
    IsTimed = duration_ms > 0;
    EndMs = IsTimed ? ClockMs(now_ms) + duration_ms : 0;
    IsChanged = true;
}

void RumbleRequest::Stop()
{
    Low = 0;
    High = 0;
    IsTimed = false;
    EndMs = 0;
    IsRefused = false;
    IsNudged = false;
}

std::optional<RumbleCommand> RumbleRequest::Update(int64_t now_ms, bool is_focused, bool is_skipping)
{
    const int64_t clock_ms = ClockMs(now_ms);
    // a timed rumble belongs to the moment it was asked for: one that a skip catches running is dropped, as one asked
    // for during the skip is
    if (IsTimed && ((clock_ms >= EndMs) || is_skipping))
        Stop();

    if (!IsActive() || !is_focused || is_skipping)
    {
        if (!IsSent)
            return std::nullopt;
        IsSent = false;
        return RumbleCommand{};
    }
    const bool is_keep_alive_due = now_ms >= KeepAliveMs;
    if (IsSent && !IsChanged && !is_keep_alive_due)
        return std::nullopt;

    // only a keep-alive alternates the strengths: a command for a changed request, or the first one after the motors
    // were stopped, has the ones of the last
    if (IsSent && is_keep_alive_due)
        IsNudged = !IsNudged;
    if (!IsSent || is_keep_alive_due)
        KeepAliveMs = now_ms + kKeepAliveMs;
    IsSent = true;
    IsChanged = false;
    const int64_t remaining_ms = IsTimed ? (EndMs - clock_ms) : kMaxRumbleCommandMs;
    return RumbleCommand{IsNudged ? NudgedStrength(Low) : Low, IsNudged ? NudgedStrength(High) : High,
                         static_cast<uint32_t>(std::min(remaining_ms, kMaxRumbleCommandMs))};
}

bool RumbleRequest::Refused()
{
    const bool is_first = !IsRefused;
    IsRefused = true;
    IsSent = false;
    return is_first;
}

void RumbleRequest::Suspend(int64_t now_ms)
{
    if (SuspendedAtMs < 0)
        SuspendedAtMs = now_ms;
}

void RumbleRequest::Resume(int64_t now_ms)
{
    if (SuspendedAtMs < 0)
        return;
    // the motors were stopped with the loss of focus (IsSent is false): the next update sends what remains
    if (IsTimed)
        EndMs += now_ms - SuspendedAtMs;
    SuspendedAtMs = -1;
}

// The time of the rumble requests: real time, the engine's steady clock
static int64_t RumbleNowMs()
{
    return ToMilliseconds(Clock::now().time_since_epoch());
}

// Whether SDL reports rumble motors on the joystick: a hint, which some drivers give for every device. An SDL older than
// 2.0.18 (a system library, debian/rules) cannot tell, and the request goes to the device as for one with motors.
static bool HasRumbleMotors(SDL_Joystick *sdl_joy)
{
#if SDL_VERSION_ATLEAST(2, 0, 18)
    return SDL_JoystickHasRumble(sdl_joy) == SDL_TRUE;
#else
    return sdl_joy != nullptr;
#endif
}

// SDL leaves a DualShock 4 or a DualSense on Bluetooth in its simple report mode, in which it cannot rumble (and
// reports no motors), unless this hint is set; the DualSense follows it while its own hint is not set. The switch lasts
// until the pad is turned off and confuses DirectInput programs started after it, so it is made only once a script
// asks about or for rumble, never for a game that has none. SDL's drivers take the hint for the pads that are open too.
// It does not override the environment variable of the same name, with which a player keeps the simple mode.
static void AllowBluetoothRumble()
{
#ifdef SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE
    static bool is_allowed = false; // the process's, as the joysticks are
    if (is_allowed)
        return;
    is_allowed = true;
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
#endif
}

// Sends the joystick's motors what its rumble request needs now, if anything
static void SendRumble(JoystickImpl &joy, int64_t now_ms)
{
    const bool is_focused = !EngineServices::Current().SwitchedAway;
    const bool is_skipping = Game::Current().Play.FastForward != 0;
    const std::optional<RumbleCommand> command = joy.Rumble.Update(now_ms, is_focused, is_skipping);
    if (!command)
        return;
    const bool is_stop = (command->Low == 0) && (command->High == 0);
    // A refused stop has nothing to stop. A refused start is asked again by the next update: SDL's raw input driver on
    // Windows takes none before it has matched the pad to its XInput slot, which needs a button press
    if ((SDL_JoystickRumble(joy.sdlJoystick, command->Low, command->High, command->DurationMs) != 0) && !is_stop &&
        joy.Rumble.Refused())
        Debug::Printf("Joystick %d refuses to rumble, asking again: %s", static_cast<int>(joy.sdlJoystickID),
                      SDL_GetError());
}

void UpdateJoystickRumble()
{
    int64_t now_ms = -1; // read once, and only when a joystick has something to do: this runs on every frame
    for (JoystickImpl &joy : _joysticks)
    {
        if (joy.Rumble.IsIdle())
            continue;
        if (now_ms < 0)
            now_ms = RumbleNowMs();
        SendRumble(joy, now_ms);
    }
}

void SuspendJoystickRumbleClock()
{
    const int64_t now_ms = RumbleNowMs();
    for (JoystickImpl &joy : _joysticks)
        joy.Rumble.Suspend(now_ms);
}

void ResumeJoystickRumbleClock()
{
    const int64_t now_ms = RumbleNowMs();
    for (JoystickImpl &joy : _joysticks)
        joy.Rumble.Resume(now_ms);
}

void StopJoystickRumble()
{
    const int64_t now_ms = RumbleNowMs();
    for (JoystickImpl &joy : _joysticks)
    {
        joy.Rumble.Stop();
        SendRumble(joy, now_ms);
    }
}

void add_joystick(int device_index)
{
    // in case the platform also generates connection events at start, see note in init_joystick()
    if (_joysticks.size() != device_index)
        return;

    SDL_GameController *sdl_gamepad = nullptr;
    SDL_Joystick *sdl_joy = nullptr;

    if (SDL_IsGameController(device_index))
    {
        sdl_gamepad = SDL_GameControllerOpen(device_index);
        sdl_joy = SDL_GameControllerGetJoystick(sdl_gamepad);
    }
    else
    {
        sdl_joy = SDL_JoystickOpen(device_index);
    }

    if (!sdl_joy)
        return;

    SDL_JoystickID sdl_id = SDL_JoystickInstanceID(sdl_joy);

    JoystickImpl joy;
    joy.sdlJoystick = sdl_joy;
    joy.sdlGameController = sdl_gamepad;
    joy.sdlJoystickID = sdl_id;
    joy.ButtonCount = SDL_JoystickNumButtons(sdl_joy);
    _joysticks.push_back(joy);
}

void remove_joystick(int instance_id)
{
    // the handles of the script objects, by joystick index; never longer than the list of joysticks
    std::vector<int> &handles = Game::Current().Handles.Joysticks;
    SDL_JoystickID sdl_id = instance_id;
    auto it = std::find_if(_joysticks.begin(), _joysticks.end(),
                           [sdl_id](const JoystickImpl &joystick) { return joystick.sdlJoystickID == sdl_id; });

    // remove the joystick from list if it was found
    if (it != _joysticks.end())
    {
        const size_t index = static_cast<size_t>(it - _joysticks.begin());
        if (index < handles.size())
        {
            // mark the script object as invalid and release the internal reference to it
            if (handles[index] > 0)
            {
                auto *script_joy = static_cast<ScriptJoystick *>(ccGetObjectAddressFromHandle(handles[index]));
                script_joy->Invalidate();
                ccReleaseObjectReference(handles[index]);
            }
            handles.erase(handles.begin() + index);
        }

        // SDL keeps a device open until it is closed, also after it was unplugged; closing the game controller closes
        // its joystick, which stops a running rumble
        if (it->sdlGameController)
            SDL_GameControllerClose(it->sdlGameController);
        else
            SDL_JoystickClose(it->sdlJoystick);
        _joysticks.erase(it);
    }

    for (size_t i = 0; i < handles.size(); i++)
    {
        if (handles[i] > 0)
        {
            auto *script_joy = static_cast<ScriptJoystick *>(ccGetObjectAddressFromHandle(handles[i]));
            script_joy->SetID(static_cast<int>(i));
        }
    }
}

// Adds the joysticks that are already connected. On desktop platforms SDL seems to generate a connection event
// for each of them anyway, and add_joystick() ignores the repeated ones.
void init_joystick()
{
    if (!_joysticks.empty())
        return;
    int joy_count = SDL_NumJoysticks();
    for (int i = 0; i < joy_count; i++)
    {
        add_joystick(i);
    }
}

void JoystickConnectionEvent(const SDL_JoyDeviceEvent &event)
{
    if (event.type == SDL_JOYDEVICEADDED)
        add_joystick(event.which);
    else if (event.type == SDL_JOYDEVICEREMOVED)
        remove_joystick(event.which);
}

int32_t Joystick_GetJoystickCount()
{
    return static_cast<int32_t>(_joysticks.size());
}

ScriptJoystick *Joystick_GetiJoysticks(int i)
{
    if (i < 0 || i >= _joysticks.size())
        return nullptr;

    std::vector<int> &handles = Game::Current().Handles.Joysticks;
    if (static_cast<size_t>(i) < handles.size() && handles[i] > 0)
    {
        return static_cast<ScriptJoystick *>(ccGetObjectAddressFromHandle(handles[i]));
    }

    ScriptJoystick *new_joy = new ScriptJoystick(i);
    int handle = ccRegisterManagedObject(new_joy, new_joy);
    // make sure an internal reference is kept
    ccAddObjectReference(handle);
    if (handles.size() <= static_cast<size_t>(i))
        handles.resize(static_cast<size_t>(i) + 1);
    handles[i] = handle;
    return new_joy;
}

bool Joystick_IsAnyButtonDown(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    if (joy_impl.sdlGameController != nullptr)
    {
        for (int button = SDL_CONTROLLER_BUTTON_A; button < SDL_CONTROLLER_BUTTON_MAX; button++)
        {
            if (SDL_GameControllerGetButton(joy_impl.sdlGameController, static_cast<SDL_GameControllerButton>(button)))
            {
                return true;
            }
        }
    }
    else
    {
        int button_count = joy_impl.ButtonCount;
        for (int button = 0; button < button_count; button++)
        {
            if (SDL_JoystickGetButton(joy_impl.sdlJoystick, button) > 0)
            {
                return true;
            }
        }
    }
    return false;
}

int Joystick_IsConnected(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return 0;
    return SDL_JoystickGetAttached(_joysticks[joy->GetID()].sdlJoystick) ? 1 : 0;
}

int Joystick_IsGamepad(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return 0;
    return _joysticks[joy->GetID()].sdlGameController != nullptr;
}

const char *Joystick_GetName(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return nullptr;
    auto const &joy_impl = _joysticks[joy->GetID()];
    const char *name_str = SDL_JoystickName(joy_impl.sdlJoystick);
    if (!name_str)
        return nullptr;
    return CreateNewScriptString(name_str);
}

int Joystick_IsGamepadButtonDown(ScriptJoystick *joy, int button)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    return SDL_GameControllerGetButton(joy_impl.sdlGameController,
                                       Gamepad_Button_AGStoSDL(static_cast<eAGSGamepad_Button>(button)));
}

float Joystick_GetGamepadAxis(ScriptJoystick *joy, int axis, float dead_zone)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    int axis_val_int = SDL_GameControllerGetAxis(joy_impl.sdlGameController,
                                                 Gamepad_Axis_AGStoSDL(static_cast<eAGSGamepad_Axis>(axis)));
    return axis_to_float_with_deadzone(axis_val_int, dead_zone);
}

float Joystick_GetAxis(ScriptJoystick *joy, int axis, float dead_zone)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    int axis_count = SDL_JoystickNumAxes(joy_impl.sdlJoystick);
    if (axis < 0 || axis >= axis_count)
    {
        debug_script_warn("Warning: joystick's (id %d) axis %d is not in range (0:%d), returned 0",
                          joy_impl.sdlJoystickID, axis, axis_count);
        return 0;
    }
    int axis_val_int = SDL_JoystickGetAxis(joy_impl.sdlJoystick, axis);
    return axis_to_float_with_deadzone(axis_val_int, dead_zone);
}

int Joystick_IsButtonDown(ScriptJoystick *joy, int button)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    int button_count = joy_impl.ButtonCount;
    if (button < 0 || button >= button_count)
    {
        debug_script_warn("Warning: joystick's (id %d) button %d is not in range (0:%d), returned false",
                          joy_impl.sdlJoystickID, button, button_count);
        return 0;
    }
    return SDL_JoystickGetButton(joy_impl.sdlJoystick, button);
}


int Joystick_GetHat(ScriptJoystick *joy, int hat)
{
    if (joy->IsInvalid())
        return eAGSJoystick_Hat::eAGSJoystick_HatCentered;
    auto const &joy_impl = _joysticks[joy->GetID()];
    int hat_count = SDL_JoystickNumHats(joy_impl.sdlJoystick);
    if (hat < 0 || hat >= hat_count)
    {
        debug_script_warn("Warning: joystick's (id %d) hat %d is not in range (0:%d), returned HatCentered",
                          joy_impl.sdlJoystickID, hat, hat_count);
        return eAGSJoystick_Hat::eAGSJoystick_HatCentered;
    }
    // the eAGSJoystick_Hat values are SDL's SDL_HAT_* bits
    return SDL_JoystickGetHat(joy_impl.sdlJoystick, hat);
}

int Joystick_GetAxisCount(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    return SDL_JoystickNumAxes(joy_impl.sdlJoystick);
}

int Joystick_GetButtonCount(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    return joy_impl.ButtonCount;
}

int Joystick_GetHatCount(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return 0;
    auto const &joy_impl = _joysticks[joy->GetID()];
    return SDL_JoystickNumHats(joy_impl.sdlJoystick);
}

bool Joystick_HasRumble(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return false;
    AllowBluetoothRumble();
    return HasRumbleMotors(_joysticks[joy->GetID()].sdlJoystick);
}

void Joystick_Rumble(ScriptJoystick *joy, float low_frequency, float high_frequency, int duration_ms)
{
    if (joy->IsInvalid())
        return;
    AllowBluetoothRumble();
    JoystickImpl &joy_impl = _joysticks[joy->GetID()];
    const int64_t now_ms = RumbleNowMs();
    if (HasRumbleMotors(joy_impl.sdlJoystick))
        joy_impl.Rumble.Request(low_frequency, high_frequency, duration_ms, now_ms,
                                Game::Current().Play.FastForward != 0);
    else
        joy_impl.Rumble.Stop();
    SendRumble(joy_impl, now_ms);
}

void Joystick_StopRumble(ScriptJoystick *joy)
{
    if (joy->IsInvalid())
        return;
    JoystickImpl &joy_impl = _joysticks[joy->GetID()];
    joy_impl.Rumble.Stop();
    SendRumble(joy_impl, RumbleNowMs());
}

//=============================================================================
//
// Script API Functions
//
//=============================================================================
