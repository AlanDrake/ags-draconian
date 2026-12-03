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
#include "util/timer.h"

#include <thread>

#include "device/sys_events.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_services.h"
#include "platform/platform.h"
#if defined(AGS_DISABLE_THREADS)
#include "media/audio/audio_core.h"
#include "media/video/video_core.h"
#endif
#if AGS_PLATFORM_OS_EMSCRIPTEN
#include "SDL.h"
#endif

using namespace AGS::Engine;

namespace
{

const auto MAXIMUM_FALL_BEHIND = 3; // number of full frames

auto tick_duration = std::chrono::microseconds(1000000LL / 40);
auto framerate = 0;
auto framerate_maxed = false;

auto last_tick_time = Clock::now();
auto next_frame_timestamp = Clock::now();

} // namespace

std::chrono::microseconds GetFrameDuration()
{
    if (framerate_maxed)
    {
        return std::chrono::microseconds(0);
    }
    return tick_duration;
}

int setTimerFps(int new_fps, bool max_fps_mode)
{
    assert(new_fps >= 0);
    if (new_fps <= 0)
        return framerate;
    int old_fps = framerate;
    tick_duration = std::chrono::microseconds(1000000LL / new_fps);
    framerate = new_fps;
    framerate_maxed = max_fps_mode;
    // Update next frame time
    next_frame_timestamp = last_tick_time + tick_duration;
    return old_fps;
}

bool isTimerFpsMaxed()
{
    return framerate_maxed;
}

void WaitForNextFrame()
{
    EngineServices &services = EngineServices::Current();
    // Do the last polls on this frame, if necessary
#if defined(AGS_DISABLE_THREADS)
    audio_core_entry_poll();
    video_core_entry_poll();
#endif

    const auto now = Clock::now();
    const auto frame_duration = GetFrameDuration();

    // early exit if we're trying to maximise framerate
    if (frame_duration <= std::chrono::milliseconds::zero())
    {
        last_tick_time = next_frame_timestamp;
        next_frame_timestamp = now;

        // suspend while the game is being switched out
        while (services.GameUpdateSuspend && (!services.WantExit) && (!services.AbortEngine))
        {
            sys_evt_process_pending();
            services.Platform->YieldCPU();
        }
        return;
    }

    // jump ahead if we're lagging
    if (next_frame_timestamp < (now - MAXIMUM_FALL_BEHIND * frame_duration))
    {
        next_frame_timestamp = now;
    }

    auto frame_time_remaining = next_frame_timestamp - now;
    if (frame_time_remaining > std::chrono::milliseconds::zero())
    {
#if AGS_PLATFORM_OS_EMSCRIPTEN
        // pass the time as negative in Emscripten Platform Driver
        services.Platform->Delay(-ToMilliseconds(frame_time_remaining));
#else
        std::this_thread::sleep_for(frame_time_remaining);
#endif
    }

    last_tick_time = next_frame_timestamp;
    next_frame_timestamp += frame_duration;

    // suspend while the game is being switched out
    while (services.GameUpdateSuspend && (!services.WantExit) && (!services.AbortEngine))
    {
        sys_evt_process_pending();
        services.Platform->YieldCPU();
    }
}

void skipMissedTicks()
{
    last_tick_time = Clock::now();
    next_frame_timestamp = Clock::now();
}
