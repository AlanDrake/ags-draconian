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
// The main backend interface.
//
// TODO: split up later if it gets filled with functions in all categories.
//
//=============================================================================
#pragma once

#include <vector>

#include "gfx/gfx_defines.h"
#include "platform/platform.h"
#include "util/string.h"

using AGS::Common::String;

// The system configuration (platform/base/engine_services.h); the one in use is EngineServices::SysConfig
struct SystemConfig;

// Initializes main backend system;
// should be called before anything else backend related.
// Returns 0 on success, non-0 on failure.
int sys_main_init(/*config*/);
void sys_set_config(const SystemConfig &cfg);
// Configure the display size reference for the event handling system
void sys_set_display_size_ref(const Size &mode);
// Shutdown main backend system;
// should be called last, after everything else backend related is shutdown.
void sys_main_shutdown();
// Sets whether the engine wants to update while the window has no focus.
// TODO: this is a placeholder at the moment, check later if we need any implementation
void sys_set_background_mode(bool on);

// Display utilities.
//
int sys_get_display_count();
bool sys_is_display_valid(int display_index);
// Queries the display index on which the window is currently positioned.
// Returns default display index in case window does not exist yet, or on any error.
int sys_get_window_display_index();
// Queries current desktop resolution from the display that hosts game window.
bool sys_get_desktop_resolution(int &width, int &height);
// Queries current desktop resolution from the requested display.
bool sys_get_desktop_resolution(int display_index, int &width, int &height);
// Queries supported desktop modes.
void sys_get_desktop_modes(int display_index, std::vector<AGS::Engine::DisplayMode> &display_modes,
                           int color_depth = 0);
// Sets output driver for the backend's renderer
// TODO: consider make part of the SDLRendererGraphicsDriver later
void sys_renderer_set_output(const String &name);

// The player's languages.
//
// The player's preferred languages, most preferred first, each once, in the form of a game's text language ("de_CH",
// "fr"; sys_make_language_name), as the OS gives them through SDL_GetPreferredLocales at this call: Windows the
// display languages, macOS and iOS the Language & Region list, Android the device's one locale, a browser its own
// list; Linux and FreeBSD the environment in gettext's order (sys_make_gettext_languages), which SDL does not keep. The
// environment variable SDL_PREFERRED_LOCALES ("de_CH,fr") replaces what the OS gives, everywhere. Empty when the OS
// gives no language, or, but on Linux and FreeBSD, when SDL is older than 2.0.14.
std::vector<String> sys_get_preferred_languages();
// The languages that gettext would take from these environment variables, in its order (each a value or nullptr):
// the entries of LANGUAGE, then the locale, the first set of LC_ALL, LC_MESSAGES and LANG; none if the locale is
// "C", "POSIX" or not set, in which gettext ignores LANGUAGE
std::vector<String> sys_make_gettext_languages(const char *language_list, const char *lc_all, const char *lc_messages,
                                               const char *lang);
// A language as SDL gives it, the language and its region (nullptr or "" for none), in the form of a game's text
// language: the ISO 639 language in lower case (Android's withdrawn "iw", "in", "ji" as "he", "id", "yi"), then the
// region in upper case where there is one, two letters (ISO 3166) or three digits (UN M.49: "es_419"). A script
// ("sr_Latn_RS"), a codeset or a modifier ("en_US.UTF-8@euro") is left out, as is anything after the region or from
// an extension on ("-u-", "-x-"); Chinese with a script and no region of it gets the script's usual region
// ("zh-Hant-US": "zh_TW", "zh-Hans": "zh_CN"). "" for what is not a language ("C", "POSIX").
String sys_make_language_name(const char *language, const char *region);

// Audio utilities.
//
// Tries to init the audio backend; optionally requests particular driver
bool sys_audio_init(const String &driver_name = "");
void sys_audio_shutdown();

// Window utilities.
//
struct SDL_Window;
// Creates the game window, destroying the previous one if any.
SDL_Window *sys_window_create(const char *window_title, int display_index, int w, int h, AGS::Engine::WindowMode mode,
                              int ex_flags = 0);
// Returns current game window, if one exists, or null.
SDL_Window *sys_get_window();
// Changes the window style for the given mode (fullscreen / windowed).
void sys_window_set_style(AGS::Engine::WindowMode mode, Size size = Size());
void sys_window_bring_to_front();
// Returns true if the window got exactly this size
bool sys_window_set_size(int w, int h, bool center);
// Centers the window on screen; display_index -1 means the display the window is on
void sys_window_center(int display_index = -1);
// Reduces window's size to fit into the said display bounds, and repositions to the display's center
void sys_window_fit_in_display(int display_index);
void sys_window_show_cursor(bool on);
// Locks or unlocks mouse inside the window.
// Returns new state of the mouse lock.
bool sys_window_lock_mouse(bool on);
bool sys_window_lock_mouse(bool on, const Rect &bounds);
void sys_window_set_mouse(int x, int y);
void sys_window_destroy();
void sys_window_set_title(const char *title);
// TODO: this is a placeholder, until we figure out the best way to set icon with SDL on wanted systems.
void sys_window_set_icon();

#if AGS_PLATFORM_OS_WINDOWS
void *sys_win_get_window();
#endif
