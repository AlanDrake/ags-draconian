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
#include "platform/base/sys_main.h"

#include <algorithm>
#include <cstdlib>

#include <SDL.h>
#include <SDL_syswm.h>

#include "debug/out.h"
#include "device/sys_events.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_services.h"
#include "util/geometry.h"
#include "util/string.h"
#include "util/string_compat.h"

using namespace AGS::Common;
using namespace AGS::Engine;

// TODO: perhaps refactor the whole sys_main into the singleton class at some point
struct SysMainInfo
{
    // Indicates which subsystems did we initialize
    uint32_t SDLSubsystems = 0u;
} static gl_SysMainInfo;

// ----------------------------------------------------------------------------
// INIT / SHUTDOWN
// ----------------------------------------------------------------------------

int sys_main_init(/*config*/)
{
    SDL_version version;
    SDL_GetVersion(&version);
    Debug::Printf(kDbgMsg_Info, "SDL Version: %d.%d.%d", version.major, version.minor, version.patch);
    // Disable SDL2's own touch-to-mouse emulation:
    // we are going to use our own in the engine, and only if requested by the user config
#if defined(SDL_HINT_TOUCH_MOUSE_EVENTS) && defined(SDL_HINT_MOUSE_TOUCH_EVENTS)
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#elif defined(SDL_HINT_ANDROID_SEPARATE_MOUSE_AND_TOUCH)
    SDL_SetHint(SDL_HINT_ANDROID_SEPARATE_MOUSE_AND_TOUCH, "1");
#endif
    // TODO: setup these subsystems in config rather than keep hardcoded?
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0)
    {
        Debug::Printf(kDbgMsg_Error, "Unable to initialize SDL: %s", SDL_GetError());
        return -1;
    }
    bool controller_res = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    if (!controller_res)
    {
        // In non-desktop pc platforms, there is a chance that the gamecontroller is indeed necessary
        // For now, it's better to just warn and rely on other input methods, in ags4 we can review this
        Debug::Printf(kDbgMsg_Warn, "Unable to initialize SDL Gamepad: %s", SDL_GetError());
    }
    gl_SysMainInfo.SDLSubsystems =
        SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER * controller_res;
    return 0;
}

void sys_set_config(const SystemConfig &cfg)
{
    EngineServices::Current().SysConfig = cfg;
    sys_evt_on_config_set();
}

void sys_set_display_size_ref(const Size &mode)
{
    EngineServices::Current().SysConfig.DisplayMode = mode;
}

void sys_main_shutdown()
{
    sys_window_destroy();
    sys_audio_shutdown(); // in case it's still on
    SDL_QuitSubSystem(gl_SysMainInfo.SDLSubsystems);
    SDL_Quit();
    gl_SysMainInfo.SDLSubsystems = 0u;
}

void sys_set_background_mode(bool /*on*/)
{
    // TODO: consider if we want any implementation here, and what...
}


// ----------------------------------------------------------------------------
// DISPLAY UTILS
// ----------------------------------------------------------------------------
const int DEFAULT_DISPLAY_INDEX = 0;

int sys_get_display_count()
{
    return SDL_GetNumVideoDisplays();
}

bool sys_is_display_valid(int display_index)
{
    return display_index >= 0 && display_index < SDL_GetNumVideoDisplays();
}

int sys_get_window_display_index()
{
#if (AGS_SUPPORT_MULTIDISPLAY)
    int index = -1;
    SDL_Window *window = sys_get_window();
    if (window)
        index = SDL_GetWindowDisplayIndex(window);
    return index >= 0 ? index : DEFAULT_DISPLAY_INDEX;
#else
    return DEFAULT_DISPLAY_INDEX;
#endif
}

bool sys_get_desktop_resolution(int &width, int &height)
{
    return sys_get_desktop_resolution(sys_get_window_display_index(), width, height);
}

bool sys_get_desktop_resolution(int display_index, int &width, int &height)
{
    SDL_Rect r;
    if (SDL_GetDisplayBounds(display_index, &r) != 0)
    {
        Debug::Printf(kDbgMsg_Error, "SDL_GetDisplayBounds failed: %s", SDL_GetError());
        return false;
    }
    width = r.w;
    height = r.h;
    return true;
}

void sys_get_desktop_modes(int display_index, std::vector<AGS::Engine::DisplayMode> &display_modes, int color_depth)
{
    SDL_DisplayMode mode;
    const int count = SDL_GetNumDisplayModes(display_index);
    display_modes.clear();
    for (int i = 0; i < count; ++i)
    {
        if (SDL_GetDisplayMode(display_index, i, &mode) != 0)
        {
            Debug::Printf(kDbgMsg_Error, "SDL_GetDisplayMode failed: %s", SDL_GetError());
            continue;
        }
        const int mode_depth = SDL_BITSPERPIXEL(mode.format);
        if ((color_depth == 0) || (mode_depth != color_depth))
        {
            continue;
        }
        AGS::Engine::DisplayMode dm;
        dm.DisplayIndex = display_index;
        dm.Width = mode.w;
        dm.Height = mode.h;
        dm.ColorDepth = mode_depth;
        dm.RefreshRate = mode.refresh_rate;
        display_modes.push_back(dm);
    }
}

void sys_renderer_set_output(const String &name)
{
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, name.GetCStr());
}


// ----------------------------------------------------------------------------
// THE PLAYER'S LANGUAGES
// ----------------------------------------------------------------------------

// Adds the language to the list in the form of a game's text language, unless it is none or there already
static void AddLanguage(std::vector<String> &languages, const char *language, const char *region)
{
    const String name = sys_make_language_name(language, region);
    if (!name.IsEmpty() && (std::find(languages.begin(), languages.end(), name) == languages.end()))
        languages.push_back(name);
}

std::vector<String> sys_get_preferred_languages()
{
#if AGS_PLATFORM_OS_LINUX || AGS_PLATFORM_OS_FREEBSD
    // SDL 2.30 reads LANG before LANGUAGE and neither LC_ALL nor LC_MESSAGES: the player's order is gettext's, unless
    // SDL_PREFERRED_LOCALES replaces it
#if SDL_VERSION_ATLEAST(2, 0, 14)
    const bool replaced = SDL_GetHint(SDL_HINT_PREFERRED_LOCALES) != nullptr;
#else
    const bool replaced = false;
#endif
    if (!replaced)
        return sys_make_gettext_languages(std::getenv("LANGUAGE"), std::getenv("LC_ALL"), std::getenv("LC_MESSAGES"),
                                          std::getenv("LANG"));
#endif
    std::vector<String> languages;
#if SDL_VERSION_ATLEAST(2, 0, 14)
    SDL_Locale *locales = SDL_GetPreferredLocales();
    if (!locales)
        return languages;
    for (const SDL_Locale *locale = locales; locale->language; ++locale)
        AddLanguage(languages, locale->language, locale->country);
    SDL_free(locales);
#endif
    return languages;
}

std::vector<String> sys_make_gettext_languages(const char *language_list, const char *lc_all, const char *lc_messages,
                                               const char *lang)
{
    std::vector<String> languages;
    const char *locale = (lc_all && lc_all[0]) ? lc_all : ((lc_messages && lc_messages[0]) ? lc_messages : lang);
    // in the "C" locale, as with none, gettext translates nothing and ignores LANGUAGE
    const String locale_name = String(locale).LeftSection('.').LeftSection('@');
    if (locale_name.IsEmpty() || (locale_name == "C") || (locale_name == "POSIX"))
        return languages;
    if (language_list)
    {
        for (const String &entry : String(language_list).Split(':'))
            AddLanguage(languages, entry.GetCStr(), nullptr);
    }
    AddLanguage(languages, locale, nullptr);
    return languages;
}

// Whether s is count ASCII letters, or count digits
static bool IsAsciiSubtag(const String &s, size_t count, bool digits)
{
    if (s.GetLength() != count)
        return false;
    for (size_t i = 0; i < count; ++i)
    {
        const char c = s[i];
        const char lower = static_cast<char>(c | 0x20);
        if (digits ? ((c < '0') || (c > '9')) : ((lower < 'a') || (lower > 'z')))
            return false;
    }
    return true;
}

String sys_make_language_name(const char *language, const char *region)
{
    // The language may still hold hyphens: SDL's parser cuts only at '_' (the language ends at the first, the region
    // starts after the last), macOS turns only the last '-' into '_' ("zh-Hant" and "TW"), and SDL_PREFERRED_LOCALES
    // keeps what it is given ("de-CH")
    String tag = language;
    if (region && region[0])
        tag.AppendFmt("_%s", region);
    tag = tag.LeftSection('.').LeftSection('@');
    tag.Replace('-', '_');
    const std::vector<String> subtags = tag.Split('_');
    if (subtags.empty() || !(IsAsciiSubtag(subtags[0], 2, false) || IsAsciiSubtag(subtags[0], 3, false)))
        return String();

    String name = subtags[0];
    name.MakeLower();
    // Android's resources keep the withdrawn codes of Hebrew, Indonesian and Yiddish
    if (name == "iw")
        name = "he";
    else if (name == "in")
        name = "id";
    else if (name == "ji")
        name = "yi";

    String script;
    String region_name;
    for (size_t i = 1; i < subtags.size(); ++i)
    {
        const String &subtag = subtags[i];
        if (subtag.GetLength() == 1)
            break; // an extension or a private part ("-u-...", "-x-...") ends the language's subtags
        if (IsAsciiSubtag(subtag, 4, false))
        {
            script = subtag;
        }
        else if (IsAsciiSubtag(subtag, 2, false) || IsAsciiSubtag(subtag, 3, true))
        {
            region_name = subtag;
            region_name.MakeUpper();
            break;
        }
    }
    // Chinese translations differ by script, which macOS and iOS give with any region ("zh-Hant-US") or none, where
    // Windows names them by a region ("zh-TW", "zh-CN"): a region that is not one of the script's becomes its usual one
    if (name == "zh")
    {
        if ((script.CompareNoCase("Hans") == 0) && (region_name != "CN") && (region_name != "SG") &&
            (region_name != "MY"))
            region_name = "CN";
        else if ((script.CompareNoCase("Hant") == 0) && (region_name != "TW") && (region_name != "HK") &&
                 (region_name != "MO"))
            region_name = "TW";
    }
    if (!region_name.IsEmpty())
        name.AppendFmt("_%s", region_name.GetCStr());
    return name;
}


// ----------------------------------------------------------------------------
// AUDIO UTILS
// ----------------------------------------------------------------------------

static bool try_init_audio_driver(const char *driver_name)
{
    if (driver_name)
        SDL_setenv("SDL_AUDIODRIVER", driver_name, 1);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        return false;
    SDL_AudioSpec desired{};
    SDL_AudioDeviceID device = SDL_OpenAudioDevice(NULL, SDL_FALSE, &desired, NULL, SDL_AUDIO_ALLOW_ANY_CHANGE);
    if (device)
    {
        SDL_CloseAudioDevice(device);
        return true;
    }
    else
    {
        Debug::Printf(kDbgMsg_Error, "Failed to open audio device; error: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
}

bool sys_audio_init(const String &driver_name)
{
    if ((gl_SysMainInfo.SDLSubsystems & SDL_INIT_AUDIO) != 0)
        return true;
    // IMPORTANT: we must use a combination of SDL_setenv and SDL_InitSubSystem
    // here, and NOT use SDL_AudioInit, because SDL_AudioInit does not increment
    // subsystem's reference count. Which in turn may cause problems down the
    // way when initializing any additional SDL-based audio lib or plugin;
    // at the very least - the mojoAl (OpenAL's implementation we're using).
    bool res = false;
    // If user config contained a driver request, then apply one for a try;
    // then try to initialize audio driver, with either requested driver name,
    // or a driver name set by an environment variable, or default driver.
    if (!driver_name.IsEmpty())
    {
        Debug::Printf("Requested audio driver: %s", driver_name.GetCStr());
        res = try_init_audio_driver(driver_name.GetCStr());
    }
    else
    {
        const char *env_drv = SDL_getenv("SDL_AUDIODRIVER");
        Debug::Printf("Requested audio driver: %s", env_drv ? env_drv : "default");
        res = try_init_audio_driver(nullptr);
    }
    // If there have been an explicit request that failed, then try to force
    // SDL to go through a list of supported drivers and see if that succeeds.
    const char *env_drv = SDL_getenv("SDL_AUDIODRIVER");
    if (!res && env_drv)
    {
        Debug::Printf(kDbgMsg_Error, "Failed to initialize requested audio driver '%s'; error: %s", env_drv,
                      SDL_GetError());
        Debug::Printf("Attempt to initialize any audio driver from the known list");
        res = try_init_audio_driver("");
    }
    // Finally, if that failed, also try "dummy" driver. SDL2 does not try that
    // unless explicitly asked for.
    if (!res && (!env_drv || ags_stricmp(env_drv, "dummy") != 0))
    {
        Debug::Printf(kDbgMsg_Error, "Failed to initialize any audio driver suitable for this plaform; error: %s",
                      SDL_GetError());
        Debug::Printf("Attempt to initialize \"dummy\" audio driver");
        res = try_init_audio_driver("dummy");
    }

    if (res)
        Debug::Printf(kDbgMsg_Info, "Audio driver: %s", SDL_GetCurrentAudioDriver());
    else
        Debug::Printf(kDbgMsg_Error, "Failed to initialize any audio driver; error: %s", SDL_GetError());
    gl_SysMainInfo.SDLSubsystems |= SDL_INIT_AUDIO * res;
    return res;
}

void sys_audio_shutdown()
{
    // Note: a subsystem that failed to initialize, doesn't increment ref-count
    // Additionally, we may not have init it at all, see engine_init_audio
    if ((gl_SysMainInfo.SDLSubsystems & SDL_INIT_AUDIO) != 0)
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    gl_SysMainInfo.SDLSubsystems &= ~SDL_INIT_AUDIO;
}


// ----------------------------------------------------------------------------
// WINDOW UTILS
// ----------------------------------------------------------------------------
// TODO: support multiple windows? in case we need some for diag purposes etc
static SDL_Window *window = nullptr;

SDL_Window *sys_window_create(const char *window_title, int display_index, int w, int h, WindowMode mode, int ex_flags)
{
    if (window)
    {
        sys_window_destroy();
    }
    // TODO: support display index selection (?)
    Uint32 flags = 0;
    switch (mode)
    {
    case kWnd_Windowed: flags |= SDL_WINDOW_RESIZABLE; break;
    case kWnd_Fullscreen: flags |= SDL_WINDOW_FULLSCREEN; break;
    case kWnd_FullDesktop: flags |= SDL_WINDOW_FULLSCREEN_DESKTOP; break;
    }
    flags |= ex_flags;
#if (AGS_PLATFORM_MOBILE)
    // Resizable flag is necessary for fullscreen app rotation
    flags |= SDL_WINDOW_RESIZABLE;
#endif
#if (AGS_PLATFORM_OS_IOS)
    flags |= SDL_WINDOW_ALLOW_HIGHDPI;
#endif
#if !(AGS_SUPPORT_MULTIDISPLAY)
    // Force displays setting to default on non-desktop platforms
    assert(display_index == DEFAULT_DISPLAY_INDEX);
    display_index = DEFAULT_DISPLAY_INDEX;
#endif
    window = SDL_CreateWindow(window_title, SDL_WINDOWPOS_CENTERED_DISPLAY(display_index),
                              SDL_WINDOWPOS_CENTERED_DISPLAY(display_index), w, h, flags);
#if (AGS_SUPPORT_MULTIDISPLAY)
    // SDL2 has bugs when centering a window, see: https://github.com/libsdl-org/SDL/issues/6875
    // TODO: SDL2 docs mentioned that on some systems the window border size
    // may be known only after the window is displayed, which means that
    // this may have to be called with a short delay (but how to know when?)
    if (mode == kWnd_Windowed)
        sys_window_center(display_index);
#endif
    return window;
}

SDL_Window *sys_get_window()
{
    return window;
}

void sys_window_set_style(WindowMode mode, Size size)
{
    if (!window)
        return;
    if (mode != kWnd_Windowed && !EngineServices::Current().Platform->FullscreenSupported())
        mode = kWnd_Windowed;
    // NOTE: depending on which mode we are switching to, the order of
    // actions may be different; e.g. if we are going windowed mode, then
    // we first should disable fullscreen and set new size only after;
    // if we are going fullscreen we first tell required display mode.
    switch (mode)
    {
    case kWnd_Windowed:
        SDL_SetWindowFullscreen(window, 0);
        if (!size.IsNull()) // resize + center
            sys_window_set_size(size.Width, size.Height, true);
        SDL_SetWindowResizable(window, SDL_TRUE);
        break;
    case kWnd_Fullscreen:
        if (!size.IsNull())
            SDL_SetWindowSize(window, size.Width, size.Height);
        SDL_SetWindowDisplayMode(window, nullptr); // use window size
        SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN);
        break;
    case kWnd_FullDesktop: SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP); break;
    }
}

void sys_window_bring_to_front()
{
    if (!window)
        return;
    SDL_RaiseWindow(window);
}

void sys_window_show_cursor(bool on)
{
    SDL_ShowCursor(on ? SDL_ENABLE : SDL_DISABLE);
}

bool sys_window_lock_mouse(bool on)
{
    return sys_window_lock_mouse(on, Rect());
}

bool sys_window_lock_mouse(bool on, const Rect &bounds)
{
    if (!window)
        return false;
    SDL_SetWindowGrab(window, static_cast<SDL_bool>(on));
#if SDL_VERSION_ATLEAST(2, 0, 18)
    if (on && !bounds.IsEmpty())
    {
        SDL_Rect rect;
        rect.x = bounds.Left;
        rect.y = bounds.Top;
        rect.w = bounds.GetWidth();
        rect.h = bounds.GetHeight();
        SDL_SetWindowMouseRect(window, &rect);
    }
    else
    {
        SDL_SetWindowMouseRect(window, nullptr);
    }
#endif         // SDL_VERSION_ATLEAST(2, 0, 18)
    return on; // TODO: test if successful?
}

void sys_window_set_mouse(int x, int y)
{
    if (!window)
        return;
    if (!EngineServices::Current().SysConfig.MouseEnabled)
        return;
    SDL_WarpMouseInWindow(window, x, y);
}

void sys_window_destroy()
{
    if (window)
    {
        SDL_DestroyWindow(window);
        window = nullptr;
    }
}

void sys_window_set_title(const char *title)
{
    if (window)
    {
        SDL_SetWindowTitle(window, title);
    }
}

void sys_window_set_icon()
{
    if (window)
    {
        SDL_Surface *icon = EngineServices::Current().Platform->CreateWindowIcon();
        if (!icon)
            return; // no icon
        SDL_SetWindowIcon(window, icon);
        SDL_FreeSurface(icon);
    }
}

bool sys_window_set_size(int w, int h, bool center)
{
    if (window)
    {
        SDL_SetWindowSize(window, w, h);
        if (center)
            sys_window_center();
        int new_w, new_h;
        SDL_GetWindowSize(window, &new_w, &new_h);
        return new_w == w && new_h == h;
    }
    return false;
}

void sys_window_center(int display_index)
{
    if (!window)
        return;
#if (AGS_SUPPORT_MULTIDISPLAY)
    if (display_index < 0)
        display_index = SDL_GetWindowDisplayIndex(window);
    // SDL2 either does not assume the working area & taskbars when centering
    // the window, or ignores the size of the window borders;
    // so center it ourselves, see: https://github.com/libsdl-org/SDL/issues/6875
    SDL_Rect bounds;
    if (SDL_GetDisplayUsableBounds(display_index, &bounds) != 0)
        return;
    int w = 0, h = 0;
    int border_left = 0, border_top = 0, border_right = 0, border_bottom = 0;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GetWindowBordersSize(window, &border_top, &border_left, &border_bottom, &border_right);
    // TODO: confirm that SDL_SetWindowPosition places the client rect (not the frame) at this position
    int x = bounds.x + border_left + (bounds.w - (w + border_left + border_right)) / 2;
    int y = bounds.y + border_top + (bounds.h - (h + border_top + border_bottom)) / 2;
    SDL_SetWindowPosition(window, x, y);
#else // !AGS_SUPPORT_MULTIDISPLAY
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
#endif
}

void sys_window_fit_in_display(int display_index)
{
    if (!window)
        return;
#if (AGS_SUPPORT_MULTIDISPLAY)
    SDL_Rect bounds;
    if (SDL_GetDisplayUsableBounds(display_index, &bounds) != 0)
        return;
    int w = 0, h = 0;
    SDL_GetWindowSize(window, &w, &h);
    if (w > bounds.w || h > bounds.h)
    {
        SDL_SetWindowSize(window, std::min(bounds.w, w), std::min(bounds.h, h));
    }
    sys_window_center(display_index);
#else // !AGS_SUPPORT_MULTIDISPLAY
    // Dummy implementation for the time being
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
#endif
}

#if AGS_PLATFORM_OS_WINDOWS
void *sys_win_get_window()
{
    if (!window)
        return nullptr;
    SDL_SysWMinfo wm_info;
    SDL_VERSION(&wm_info.version);
    SDL_GetWindowWMInfo(window, &wm_info);
    HWND hwnd = wm_info.info.win.window;
    return hwnd;
}
#endif
