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
// Joystick rumble without a device: the request that Joystick.Rumble and StopRumble keep (RumbleRequest), driven
// through its start, its end, the keep-alive commands (which also renew a request longer than SDL's 65 535 ms), a
// refusal by the device, the loss and return of the focus with the game suspended or running in the background, and
// a skipped cutscene; each step reads the command that would go to SDL_JoystickRumble. Times are milliseconds of one
// made-up clock.
//
//=============================================================================
#include <cmath>
#include <limits>
#include <optional>

#include "game/input/joystick.h"
#include "gtest/gtest.h"

namespace
{

constexpr bool kFocused = true;
constexpr bool kUnfocused = false;
constexpr bool kSkipping = true;
constexpr bool kNotSkipping = false;
constexpr uint16_t kFull = 0xFFFF;
// Full strength in a keep-alive command that has the strengths a step off
constexpr uint16_t kFullOff = kFull - RumbleRequest::kKeepAliveStep;
constexpr int64_t kKeepAliveMs = RumbleRequest::kKeepAliveMs;
// The longest command
constexpr uint32_t kMaxMs = static_cast<uint32_t>(RumbleRequest::kMaxRumbleCommandMs);

void ExpectCommand(const std::optional<RumbleCommand> &command, uint16_t low, uint16_t high, uint32_t duration_ms)
{
    if (!command)
    {
        ADD_FAILURE() << "no command, expected " << low << ", " << high << " for " << duration_ms << " ms";
        return;
    }
    EXPECT_EQ(command->Low, low);
    EXPECT_EQ(command->High, high);
    EXPECT_EQ(command->DurationMs, duration_ms);
}

void ExpectStop(const std::optional<RumbleCommand> &command)
{
    ExpectCommand(command, 0, 0, 0);
}

// A request of full strength on both motors, sent at time 0
RumbleRequest Running(int duration_ms)
{
    RumbleRequest rumble;
    rumble.Request(1.0f, 1.0f, duration_ms, 0, kNotSkipping);
    rumble.Update(0, kFocused, kNotSkipping);
    return rumble;
}

} // namespace

TEST(JoystickRumble, StartsAtOnceWithTheStrengthsAsked)
{
    RumbleRequest rumble;
    EXPECT_TRUE(rumble.IsIdle());
    rumble.Request(1.0f, 0.5f, 1000, 0, kNotSkipping);
    ExpectCommand(rumble.Update(0, kFocused, kNotSkipping), kFull, 32768, 1000);
    // the motors have it: nothing more until a keep-alive is due
    EXPECT_FALSE(rumble.Update(10, kFocused, kNotSkipping));
    EXPECT_FALSE(rumble.Update(kKeepAliveMs - 1, kFocused, kNotSkipping));
}

TEST(JoystickRumble, KeepAliveRepeatsTheCommandWithTheStrengthsAStepOffEveryOtherTime)
{
    RumbleRequest rumble = Running(1000);
    ExpectCommand(rumble.Update(kKeepAliveMs, kFocused, kNotSkipping), kFullOff, kFullOff, 900);
    EXPECT_FALSE(rumble.Update(150, kFocused, kNotSkipping));
    ExpectCommand(rumble.Update(2 * kKeepAliveMs, kFocused, kNotSkipping), kFull, kFull, 800);
    // an update that comes late: the next keep-alive counts from it
    ExpectCommand(rumble.Update(350, kFocused, kNotSkipping), kFullOff, kFullOff, 650);
    EXPECT_FALSE(rumble.Update(449, kFocused, kNotSkipping));
    ExpectCommand(rumble.Update(450, kFocused, kNotSkipping), kFull, kFull, 550);

    // a weak strength steps up, and a motor that is off stays off
    RumbleRequest weak;
    weak.Request(0.25f, 0.0f, 0, 0, kNotSkipping);
    ExpectCommand(weak.Update(0, kFocused, kNotSkipping), 16384, 0, kMaxMs);
    ExpectCommand(weak.Update(kKeepAliveMs, kFocused, kNotSkipping), 16384 + RumbleRequest::kKeepAliveStep, 0, kMaxMs);
}

TEST(JoystickRumble, TimedRequestEndsWithAStop)
{
    RumbleRequest rumble = Running(1000);
    ExpectStop(rumble.Update(1000, kFocused, kNotSkipping));
    EXPECT_TRUE(rumble.IsIdle());
    EXPECT_FALSE(rumble.Update(1001, kFocused, kNotSkipping));
}

TEST(JoystickRumble, UntimedRequestAsksForTheLongestCommandEveryTime)
{
    RumbleRequest rumble;
    rumble.Request(1.0f, 1.0f, 0, 0, kNotSkipping);
    ExpectCommand(rumble.Update(0, kFocused, kNotSkipping), kFull, kFull, kMaxMs);
    ExpectCommand(rumble.Update(kKeepAliveMs, kFocused, kNotSkipping), kFullOff, kFullOff, kMaxMs);
    // long after SDL's limit it is still asked for
    ExpectCommand(rumble.Update(200000, kFocused, kNotSkipping), kFull, kFull, kMaxMs);
    EXPECT_TRUE(rumble.IsActive());
}

TEST(JoystickRumble, TimedRequestLongerThanSdlTakesIsRenewedThenEnds)
{
    RumbleRequest rumble;
    rumble.Request(1.0f, 1.0f, 100000, 0, kNotSkipping);
    ExpectCommand(rumble.Update(0, kFocused, kNotSkipping), kFull, kFull, kMaxMs);
    ExpectCommand(rumble.Update(kKeepAliveMs, kFocused, kNotSkipping), kFullOff, kFullOff, kMaxMs);
    // what remains fits in one command
    ExpectCommand(rumble.Update(40000, kFocused, kNotSkipping), kFull, kFull, 60000);
    ExpectCommand(rumble.Update(99999, kFocused, kNotSkipping), kFullOff, kFullOff, 1);
    ExpectStop(rumble.Update(100000, kFocused, kNotSkipping));
}

TEST(JoystickRumble, SameStrengthsAskedOnEveryLoopMoveTheEndAndKeepTheKeepAlive)
{
    // a script that calls Rumble(1.0, 1.0, 50) on every loop while a button is down
    RumbleRequest rumble = Running(50);
    for (int64_t now_ms = 16; now_ms < kKeepAliveMs; now_ms += 16)
    {
        rumble.Request(1.0f, 1.0f, 50, now_ms, kNotSkipping);
        // the strengths of the last command: SDL takes it as a new end and sends the device nothing
        ExpectCommand(rumble.Update(now_ms, kFocused, kNotSkipping), kFull, kFull, 50);
    }
    // the keep-alive was not put off by the repeated calls
    rumble.Request(1.0f, 1.0f, 50, 112, kNotSkipping);
    ExpectCommand(rumble.Update(112, kFocused, kNotSkipping), kFullOff, kFullOff, 50);
    rumble.Request(1.0f, 1.0f, 50, 128, kNotSkipping);
    ExpectCommand(rumble.Update(128, kFocused, kNotSkipping), kFullOff, kFullOff, 50);
    // the button is up: it ends 50 ms after the last call
    EXPECT_FALSE(rumble.Update(177, kFocused, kNotSkipping));
    ExpectStop(rumble.Update(178, kFocused, kNotSkipping));
}

TEST(JoystickRumble, RefusedCommandIsAskedAgainForTheTimeLeft)
{
    RumbleRequest rumble;
    rumble.Request(1.0f, 1.0f, 2000, 0, kNotSkipping);
    ExpectCommand(rumble.Update(0, kFocused, kNotSkipping), kFull, kFull, 2000);
    EXPECT_TRUE(rumble.Refused()) << "the first refusal of the request";
    ExpectCommand(rumble.Update(16, kFocused, kNotSkipping), kFull, kFull, 1984);
    EXPECT_FALSE(rumble.Refused());
    // taken this time: nothing more until a keep-alive is due
    ExpectCommand(rumble.Update(32, kFocused, kNotSkipping), kFull, kFull, 1968);
    EXPECT_FALSE(rumble.Update(48, kFocused, kNotSkipping));
    ExpectStop(rumble.Update(2000, kFocused, kNotSkipping));

    // refused to its end: no stop for motors that never ran, and the next request's refusal is a first one again
    rumble.Request(1.0f, 1.0f, 100, 3000, kNotSkipping);
    ExpectCommand(rumble.Update(3000, kFocused, kNotSkipping), kFull, kFull, 100);
    EXPECT_TRUE(rumble.Refused());
    EXPECT_FALSE(rumble.Update(3100, kFocused, kNotSkipping));
    EXPECT_TRUE(rumble.IsIdle());
}

TEST(JoystickRumble, FocusLostInTheBackgroundStopsTheMotorsWhileTheClockRuns)
{
    RumbleRequest rumble = Running(2000);
    ExpectStop(rumble.Update(500, kUnfocused, kNotSkipping));
    EXPECT_FALSE(rumble.Update(1000, kUnfocused, kNotSkipping));
    // focus back: the 500 ms still to go
    ExpectCommand(rumble.Update(1500, kFocused, kNotSkipping), kFull, kFull, 500);
    ExpectStop(rumble.Update(2000, kFocused, kNotSkipping));
}

TEST(JoystickRumble, TimedRequestThatEndedInTheBackgroundDoesNotComeBack)
{
    RumbleRequest rumble = Running(1000);
    ExpectStop(rumble.Update(100, kUnfocused, kNotSkipping));
    EXPECT_FALSE(rumble.Update(3000, kFocused, kNotSkipping));
    EXPECT_TRUE(rumble.IsIdle());
}

TEST(JoystickRumble, SuspendedGameStopsTheClockOfATimedRequest)
{
    RumbleRequest rumble = Running(2000);
    rumble.Suspend(500);
    ExpectStop(rumble.Update(500, kUnfocused, kNotSkipping));
    // long past its end in real time, but the clock stands at 500
    EXPECT_FALSE(rumble.Update(10000, kUnfocused, kNotSkipping));
    EXPECT_TRUE(rumble.IsActive());
    rumble.Resume(10000);
    ExpectCommand(rumble.Update(10000, kFocused, kNotSkipping), kFull, kFull, 1500);
    EXPECT_FALSE(rumble.Update(10050, kFocused, kNotSkipping));
    ExpectStop(rumble.Update(11500, kFocused, kNotSkipping));
}

TEST(JoystickRumble, RequestWhileSuspendedStartsItsClockOnResume)
{
    RumbleRequest rumble;
    rumble.Suspend(1000);
    rumble.Request(1.0f, 1.0f, 500, 5000, kNotSkipping);
    EXPECT_FALSE(rumble.Update(5000, kUnfocused, kNotSkipping));
    rumble.Resume(6000);
    ExpectCommand(rumble.Update(6000, kFocused, kNotSkipping), kFull, kFull, 500);
}

TEST(JoystickRumble, UntimedRequestGoesOnWhenTheFocusIsBack)
{
    for (bool is_suspended : {false, true})
    {
        RumbleRequest rumble = Running(0);
        if (is_suspended)
            rumble.Suspend(100);
        ExpectStop(rumble.Update(100, kUnfocused, kNotSkipping));
        EXPECT_FALSE(rumble.Update(200000, kUnfocused, kNotSkipping));
        if (is_suspended)
            rumble.Resume(200000);
        ExpectCommand(rumble.Update(200000, kFocused, kNotSkipping), kFull, kFull, kMaxMs);
    }
}

TEST(JoystickRumble, ResumeWithoutSuspendChangesNothing)
{
    RumbleRequest rumble = Running(2000);
    rumble.Resume(1000);
    ExpectCommand(rumble.Update(1999, kFocused, kNotSkipping), kFullOff, kFullOff, 1);
    ExpectStop(rumble.Update(2000, kFocused, kNotSkipping));
}

TEST(JoystickRumble, TimedRequestDuringACutsceneSkipCountsAsStop)
{
    RumbleRequest rumble = Running(0);
    ExpectStop(rumble.Update(10, kFocused, kSkipping));
    rumble.Request(1.0f, 1.0f, 500, 20, kSkipping);
    EXPECT_FALSE(rumble.IsActive());
    EXPECT_FALSE(rumble.Update(30, kFocused, kSkipping));
    // the skip ends: nothing to give the motors
    EXPECT_FALSE(rumble.Update(40, kFocused, kNotSkipping));
}

TEST(JoystickRumble, UntimedRequestDuringACutsceneSkipStartsWhenTheSkipEnds)
{
    RumbleRequest rumble;
    rumble.Request(0.0f, 1.0f, 0, 0, kSkipping);
    EXPECT_FALSE(rumble.Update(0, kFocused, kSkipping));
    EXPECT_FALSE(rumble.Update(100, kFocused, kSkipping));
    ExpectCommand(rumble.Update(200, kFocused, kNotSkipping), 0, kFull, kMaxMs);
}

TEST(JoystickRumble, CutsceneSkipDropsARunningTimedRequest)
{
    RumbleRequest rumble = Running(2000);
    ExpectStop(rumble.Update(100, kFocused, kSkipping));
    EXPECT_FALSE(rumble.Update(200, kFocused, kNotSkipping));
    EXPECT_TRUE(rumble.IsIdle());
}

TEST(JoystickRumble, LastCallWins)
{
    // new strengths go out exactly as asked, also when a keep-alive is due at that moment
    RumbleRequest rumble = Running(0);
    rumble.Request(0.25f, 0.0f, 500, kKeepAliveMs, kNotSkipping);
    ExpectCommand(rumble.Update(kKeepAliveMs, kFocused, kNotSkipping), 16384, 0, 500);
    ExpectStop(rumble.Update(kKeepAliveMs + 500, kFocused, kNotSkipping));
    // a timed request replaced by an untimed one does not end at the old time
    rumble = Running(1000);
    rumble.Request(1.0f, 1.0f, 0, 50, kNotSkipping);
    ExpectCommand(rumble.Update(50, kFocused, kNotSkipping), kFull, kFull, kMaxMs);
    ExpectCommand(rumble.Update(1000, kFocused, kNotSkipping), kFullOff, kFullOff, kMaxMs);
}

TEST(JoystickRumble, StopEndsTheRequestAndStopsTheMotors)
{
    RumbleRequest rumble = Running(0);
    rumble.Stop();
    ExpectStop(rumble.Update(100, kFocused, kNotSkipping));
    EXPECT_FALSE(rumble.Update(200, kFocused, kNotSkipping));
    // nothing was running: nothing to send
    RumbleRequest idle;
    idle.Stop();
    EXPECT_FALSE(idle.Update(0, kFocused, kNotSkipping));
}

TEST(JoystickRumble, StrengthsAreClampedAndNotANumberIsZero)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    RumbleRequest rumble;
    rumble.Request(2.0f, -1.0f, 0, 0, kNotSkipping);
    ExpectCommand(rumble.Update(0, kFocused, kNotSkipping), kFull, 0, kMaxMs);
    rumble.Request(nan, 0.5f, 0, 10, kNotSkipping);
    ExpectCommand(rumble.Update(10, kFocused, kNotSkipping), 0, 32768, kMaxMs);
    rumble.Request(std::numeric_limits<float>::infinity(), nan, 0, 20, kNotSkipping);
    ExpectCommand(rumble.Update(20, kFocused, kNotSkipping), kFull, 0, kMaxMs);
}

TEST(JoystickRumble, NegativeDurationOrZeroStrengthsStopWhatRuns)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    RumbleRequest rumble = Running(0);
    rumble.Request(1.0f, 1.0f, -1, 10, kNotSkipping);
    ExpectStop(rumble.Update(10, kFocused, kNotSkipping));

    rumble = Running(0);
    rumble.Request(0.0f, 0.0f, 1000, 10, kNotSkipping);
    ExpectStop(rumble.Update(10, kFocused, kNotSkipping));

    rumble = Running(0);
    rumble.Request(nan, -3.0f, 0, 10, kNotSkipping);
    ExpectStop(rumble.Update(10, kFocused, kNotSkipping));
    EXPECT_TRUE(rumble.IsIdle());
}
