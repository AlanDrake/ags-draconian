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
//
//
//=============================================================================
#pragma once

#include <cstdint>
#include <optional>

#include "SDL_events.h"
#include "SDL_gamecontroller.h"
#include "game/dynobj/script_joystick.h"

enum eAGSJoystick_Hat
{
    eAGSJoystick_HatInvalid = -1,
    eAGSJoystick_HatCentered = 0,
    eAGSJoystick_HatUp = 0x01,
    eAGSJoystick_HatRight = 0x02,
    eAGSJoystick_HatDown = 0x04,
    eAGSJoystick_HatLeft = 0x08,
    eAGSJoystick_HatRightUp = 0x03,
    eAGSJoystick_HatRightDown = 0x06,
    eAGSJoystick_HatLeftUp = 0x09,
    eAGSJoystick_HatLeftDown = 0x0C,
};

enum eAGSGamepad_Axis
{
    eAGSGamepad_AxisInvalid,
    eAGSGamepad_AxisLeftX,
    eAGSGamepad_AxisLeftY,
    eAGSGamepad_AxisRightX,
    eAGSGamepad_AxisRightY,
    eAGSGamepad_AxisTriggerLeft,
    eAGSGamepad_AxisTriggerRight,
    eAGSGamepad_AxisCount
};

enum eAGSGamepad_Button
{
    eAGSGamepad_ButtonInvalid,
    eAGSGamepad_ButtonA,
    eAGSGamepad_ButtonB,
    eAGSGamepad_ButtonX,
    eAGSGamepad_ButtonY,
    eAGSGamepad_ButtonBack,
    eAGSGamepad_ButtonGuide,
    eAGSGamepad_ButtonStart,
    eAGSGamepad_ButtonLeftStick,
    eAGSGamepad_ButtonRightStick,
    eAGSGamepad_ButtonLeftShoulder,
    eAGSGamepad_ButtonRightShoulder,
    eAGSGamepad_ButtonDpadUp,
    eAGSGamepad_ButtonDpadDown,
    eAGSGamepad_ButtonDpadLeft,
    eAGSGamepad_ButtonDpadRight,
    eAGSGamepad_ButtonCount
};

enum eAGSGamepad_InputType
{
    eAGSGamepad_InputTypeNone,
    eAGSGamepad_InputTypeAxis,
    eAGSGamepad_InputTypeButton,
    eAGSGamepad_InputTypeHat,
    eAGSGamepad_InputTypeCount,
};

struct GamepadInput
{
    SDL_JoystickID JoystickID = -1;
    eAGSGamepad_Button Button = eAGSGamepad_Button::eAGSGamepad_ButtonInvalid;
    eAGSGamepad_Axis Axis = eAGSGamepad_Axis::eAGSGamepad_AxisInvalid;
    eAGSGamepad_InputType Type = eAGSGamepad_InputType::eAGSGamepad_InputTypeNone;
};

// What goes to a joystick's motors through SDL_JoystickRumble: the strengths (0 for both stops them) and how long SDL
// keeps them running (at most kMaxRumbleCommandMs)
struct RumbleCommand
{
    uint16_t Low = 0;
    uint16_t High = 0;
    uint32_t DurationMs = 0;
};

// What the script asked a joystick's motors to do (Joystick.Rumble, Joystick.StopRumble), kept beside the device for
// the time the motors may not have it (the game is out of focus, a cutscene is being skipped), and what was last sent to
// them. Process state, not game state: no save holds it and a game exchange leaves it. The times are milliseconds of
// one steady clock, given by the caller, which lets a test drive it without a device.
struct RumbleRequest
{
    // The longest effect SDL keeps (SDL_MAX_RUMBLE_DURATION_MS); with a duration of 0 it sets no end and stops
    // repeating the command that some pads need every 2 s, so a request without an end is sent with this duration
    static constexpr int64_t kMaxRumbleCommandMs = 0xFFFF;
    // The keep-alive. Some pads (clones of the DualShock 4) rumble only for a moment after a command that changes the
    // strength, where others hold a strength until the next command; and SDL passes a command on to the device only if
    // its strengths differ from the last one's. So a running request is sent again at this interval, with the
    // strengths a step off on every other command. Measured on one such pad through XInput: a change every 150 ms
    // feels continuous, every 250 ms has gaps; a step of 2 of the device's 255 is enough and is not felt.
    static constexpr int64_t kKeepAliveMs = 100;
    static constexpr uint16_t kKeepAliveStep = 0x0202;

    // The strengths the script asked for, 0 to 0xFFFF; 0 for both: no request
    uint16_t Low = 0;
    uint16_t High = 0;
    // A timed request ends at EndMs; an untimed one lasts until it is replaced or stopped
    bool IsTimed = false;
    int64_t EndMs = 0;
    // The motors have the request (the last command was not a stop)
    bool IsSent = false;
    // The request was asked again since the last command: the next update sends it at once (new strengths, or the same
    // ones with a new end, which SDL has to learn)
    bool IsChanged = false;
    // When the next keep-alive command is due, and whether the last command had its strengths a step off
    int64_t KeepAliveMs = 0;
    bool IsNudged = false;
    // The device refused the request's command at least once
    bool IsRefused = false;
    // While the game is suspended (out of focus, not running in the background) the clock of a timed request stands
    // still at this time; -1 when not suspended
    int64_t SuspendedAtMs = -1;

    bool IsActive() const { return (Low != 0) || (High != 0); }
    // Nothing asked and nothing running: an update has nothing to do
    bool IsIdle() const { return !IsActive() && !IsSent; }

    // Joystick.Rumble: the strengths clamped to 0-1 (not a number: 0), a duration of 0 untimed. A negative duration or
    // both strengths 0 stops; so does a timed request while a cutscene is skipped (an untimed one is kept and starts
    // when the skip ends). The last call wins.
    void Request(float low, float high, int duration_ms, int64_t now_ms, bool is_skipping);
    // Joystick.StopRumble
    void Stop();
    // Ends a timed request whose time is up, or that a skipped cutscene drops, and tells what the motors need now: the
    // request while the game has the focus and no cutscene is skipped (for the time left, at most
    // kMaxRumbleCommandMs, so a longer one is renewed by the keep-alive), else a stop if they still run it; nothing if
    // they have what they need and no keep-alive is due
    std::optional<RumbleCommand> Update(int64_t now_ms, bool is_focused, bool is_skipping);
    // The device did not take the command that Update gave for it: the next update gives it again, for the time that
    // is left. Tells if it is the request's first refusal (the one worth a line in the log).
    bool Refused();
    // The game is suspended: a timed request's clock stops
    void Suspend(int64_t now_ms);
    // The game resumes: a timed request ends as much later as the game was suspended
    void Resume(int64_t now_ms);

private:
    // The time of the request's clock: the time of the suspend while suspended
    int64_t ClockMs(int64_t now_ms) const { return (SuspendedAtMs >= 0) ? SuspendedAtMs : now_ms; }
};

// Handles SDL's joystick connection and disconnection events: adds the new device to, or removes the lost one from,
// the list of joysticks that scripts see.
void JoystickConnectionEvent(const SDL_JoyDeviceEvent &event);
// Tells if the gamepad button is one of those that skip a cutscene or a video by default (A, B, X, Y).
bool is_default_gamepad_skip_button_pressed(eAGSGamepad_Button button);
// Adds the joysticks that are connected at the time of the call, unless the list is already filled.
void init_joystick();

// Gives every joystick's motors what its rumble request needs now (RumbleRequest::Update), the game's focus and a
// skipped cutscene (GameState::FastForward) deciding; called by every loop of the engine that runs frames
// (update_polled_stuff) and when the game loses or gets the focus.
void UpdateJoystickRumble();
// The game is suspended out of focus: the timed rumble requests' clocks stop (the motors are stopped by the update
// that follows the loss of focus).
void SuspendJoystickRumbleClock();
// The game gets the focus back: a suspended clock goes on, shifted by the time spent away; a no-op unless suspended.
void ResumeJoystickRumbleClock();
// Drops every joystick's rumble request and stops its motors: a successful restore and a restart start without one.
void StopJoystickRumble();

// Converts the AGS gamepad axis to the SDL one; an unknown value gives the invalid axis.
SDL_GameControllerAxis Gamepad_Axis_AGStoSDL(eAGSGamepad_Axis ags_axis);
// Converts the AGS gamepad button to the SDL one; an unknown value gives the invalid button.
SDL_GameControllerButton Gamepad_Button_AGStoSDL(eAGSGamepad_Button ags_button);
// Converts the SDL gamepad button to the AGS one; an unknown value gives the invalid button.
eAGSGamepad_Button Gamepad_Button_SDLtoAGS(SDL_GameControllerButton sdl_button);

// Script API: Joystick::get_JoystickCount
int32_t Joystick_GetJoystickCount();

// Script API: Joystick::geti_Joysticks
ScriptJoystick *Joystick_GetiJoysticks(int i);

// Script API: Joystick::get_IsAnyButtonDown
bool Joystick_IsAnyButtonDown(ScriptJoystick *joy);

// Script API: Joystick::get_IsConnected
int Joystick_IsConnected(ScriptJoystick *joy);

// Script API: Joystick::get_IsGamepad
int Joystick_IsGamepad(ScriptJoystick *joy);

// Script API: Joystick::get_Name
const char *Joystick_GetName(ScriptJoystick *joy);

// Script API: Joystick::IsGamepadButtonDown^1
int Joystick_IsGamepadButtonDown(ScriptJoystick *joy, int button);

// Script API: Joystick::GetGamepadAxis^2
float Joystick_GetGamepadAxis(ScriptJoystick *joy, int axis, float dead_zone);

// Script API: Joystick::GetAxis^2
float Joystick_GetAxis(ScriptJoystick *joy, int axis, float dead_zone);

// Script API: Joystick::IsButtonDown^1
int Joystick_IsButtonDown(ScriptJoystick *joy, int button);

// Script API: Joystick::GetHat^1
int Joystick_GetHat(ScriptJoystick *joy, int hat);

// Script API: Joystick::get_AxisCount
int Joystick_GetAxisCount(ScriptJoystick *joy);

// Script API: Joystick::get_ButtonCount
int Joystick_GetButtonCount(ScriptJoystick *joy);

// Script API: Joystick::get_HatCount
int Joystick_GetHatCount(ScriptJoystick *joy);

// Script API: Joystick::get_HasRumble; SDL's hint, which some drivers give for every device
bool Joystick_HasRumble(ScriptJoystick *joy);

// Script API: Joystick::Rumble^3; strengths 0.0 to 1.0, a duration in milliseconds of real time, 0 until stopped
void Joystick_Rumble(ScriptJoystick *joy, float low_frequency, float high_frequency, int duration_ms);

// Script API: Joystick::StopRumble^0
void Joystick_StopRumble(ScriptJoystick *joy);
