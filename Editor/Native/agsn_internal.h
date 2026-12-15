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
// What the sources of ags_editor_native share: the guard that every exported function runs its body in, the
// errors it reports, and the image handle.
//
//=============================================================================
#pragma once

#include <mutex>

#include "ags_editor_native.h"
#include "gfx/bitmapdata.h"
#include "util/error.h"

struct agsn_image
{
    AGS::Common::PixelBuffer Pixels;
    // 256 entries, 8 bits a channel; zeros for an image that is not indexed
    AGS::Common::Palette Palette{};
    // The format that the image's file held; Pixels' format for an image made by the caller
    AGS::Common::PixelFormat SourceFormat = AGS::Common::kPxFmt_Undefined;
};

namespace AgsNative
{

// A function reports an error by throwing Common's Error, whose code is the AGSN_E_* and whose message is the text
// of agsn_last_error(); the guard below turns it into the result.

// Throws AGSN_E_INVALID_ARG unless the condition holds
inline void Require(bool condition, const char *what)
{
    if (!condition)
        throw AGS::Common::Error(AGSN_E_INVALID_ARG, "%s", what);
}

// The lock of the whole process, which every call takes
std::recursive_mutex &LibraryLock();
// Clears the calling thread's error and starts the bitmap library at the first call
void BeginCall();
// Records the exception being handled as the calling thread's error; returns its AGSN_E_*
int RecordException() noexcept;

// Runs the body of a function that returns int (AGSN_OK or a negative AGSN_E_*)
template <typename Body>
int GuardResult(Body &&body) noexcept
{
    try
    {
        std::lock_guard<std::recursive_mutex> lock(LibraryLock());
        BeginCall();
        return body();
    }
    catch (...)
    {
        return RecordException();
    }
}

// Runs the body of a function that returns a handle; NULL on failure
template <typename Body>
auto GuardHandle(Body &&body) noexcept -> decltype(body())
{
    try
    {
        std::lock_guard<std::recursive_mutex> lock(LibraryLock());
        BeginCall();
        return body();
    }
    catch (...)
    {
        RecordException();
        return nullptr;
    }
}

// Runs the body of a function that returns nothing
template <typename Body>
void GuardVoid(Body &&body) noexcept
{
    try
    {
        std::lock_guard<std::recursive_mutex> lock(LibraryLock());
        BeginCall();
        body();
    }
    catch (...)
    {
        RecordException();
    }
}

// The Common pixel format of an agsn_pixel_format; kPxFmt_Undefined for an unknown value
AGS::Common::PixelFormat PixelFormatFromApi(int32_t format);
// The agsn_pixel_format of a Common pixel format; AGSN_PXFMT_UNDEFINED for one the interface lacks
int32_t PixelFormatToApi(AGS::Common::PixelFormat format);
// Copies 256 palette entries between the interface's and Common's types
void PaletteFromApi(const agsn_rgba *palette256, AGS::Common::Palette &palette);
void PaletteToApi(const AGS::Common::Palette &palette, agsn_rgba *palette256);
// Copies the caller's rows (stride bytes apart) into a new pixel buffer; checks the size and the stride
AGS::Common::PixelBuffer PixelsFromApi(int32_t width, int32_t height, AGS::Common::PixelFormat format,
                                       const uint8_t *pixels, size_t stride);

// Fails unless agsn_game_setup was called (agsn_game.cpp)
void RequireGame();
// Fails unless the number is a font that agsn_font_set loaded
void RequireFont(int font);
// RequireFont of a font and of its outline font, if it has one
void RequireFontAndOutline(int font);

} // namespace AgsNative
