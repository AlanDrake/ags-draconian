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
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>

#include "ac/def_version.h"
#include "agsn_internal.h"
#include "gfx/bitmap.h"
#include "util/common.h"
#include "util/error.h"

namespace BitmapHelper = AGS::Common::BitmapHelper;
using AGS::Common::Error;
using AGS::Common::Palette;
using AGS::Common::PixelBuffer;
using AGS::Common::PixelFormat;
using AGS::Common::kPxFmt_A8R8G8B8;
using AGS::Common::kPxFmt_Indexed1;
using AGS::Common::kPxFmt_Indexed4;
using AGS::Common::kPxFmt_Indexed8;
using AGS::Common::kPxFmt_R5G5B5;
using AGS::Common::kPxFmt_R5G6B5;
using AGS::Common::kPxFmt_R8G8B8;
using AGS::Common::kPxFmt_Undefined;

// Common's code calls quit() for an error that it cannot go on from; the library is its host: the error becomes
// the call's result. Common declares quit() without [[noreturn]] (the stubs of its tests return), which GCC and
// Clang would suggest here.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-noreturn"
#endif
void quit(const char *message)
{
    throw Error(AGSN_E_INTERNAL, "%s", message ? message : "quit");
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace AgsNative
{

static thread_local std::string LastError;

std::recursive_mutex &LibraryLock()
{
    static std::recursive_mutex lock;
    return lock;
}

void BeginCall()
{
    LastError.clear();
    static bool started = false;
    if (!started)
    {
        if (!BitmapHelper::StartBitmapLibrary())
            throw Error(AGSN_E_INTERNAL, "The bitmap library could not be started.");
        BitmapHelper::SetArgbPixelFormats();
        started = true;
    }
}

int RecordException() noexcept
{
    int code = AGSN_E_INTERNAL;
    try
    {
        try
        {
            throw;
        }
        catch (const Error &e)
        {
            code = e.Code();
            LastError = e.Message().GetCStr();
        }
        catch (const std::bad_alloc &)
        {
            LastError = "Out of memory.";
        }
        catch (const std::exception &e)
        {
            LastError = std::string("Internal error: ") + e.what();
        }
        catch (...)
        {
            LastError = "Internal error: an unknown exception.";
        }
    }
    catch (...)
    {
        // The text could not be made (no memory): the code says enough
        LastError.clear();
    }
    return code;
}

PixelFormat PixelFormatFromApi(int32_t format)
{
    switch (format)
    {
    case AGSN_PXFMT_INDEXED8: return kPxFmt_Indexed8;
    case AGSN_PXFMT_R5G5B5: return kPxFmt_R5G5B5;
    case AGSN_PXFMT_R5G6B5: return kPxFmt_R5G6B5;
    case AGSN_PXFMT_R8G8B8: return kPxFmt_R8G8B8;
    case AGSN_PXFMT_A8R8G8B8: return kPxFmt_A8R8G8B8;
    case AGSN_PXFMT_INDEXED1: return kPxFmt_Indexed1;
    case AGSN_PXFMT_INDEXED4: return kPxFmt_Indexed4;
    default: return kPxFmt_Undefined;
    }
}

int32_t PixelFormatToApi(PixelFormat format)
{
    switch (format)
    {
    case kPxFmt_Indexed8: return AGSN_PXFMT_INDEXED8;
    case kPxFmt_R5G5B5: return AGSN_PXFMT_R5G5B5;
    case kPxFmt_R5G6B5: return AGSN_PXFMT_R5G6B5;
    case kPxFmt_R8G8B8: return AGSN_PXFMT_R8G8B8;
    case kPxFmt_A8R8G8B8: return AGSN_PXFMT_A8R8G8B8;
    case kPxFmt_Indexed1: return AGSN_PXFMT_INDEXED1;
    case kPxFmt_Indexed4: return AGSN_PXFMT_INDEXED4;
    default: return AGSN_PXFMT_UNDEFINED;
    }
}

void PaletteFromApi(const agsn_rgba *palette256, Palette &palette)
{
    for (size_t i = 0; i < palette.size(); ++i)
        palette[i] = {palette256[i].r, palette256[i].g, palette256[i].b, palette256[i].a};
}

void PaletteToApi(const Palette &palette, agsn_rgba *palette256)
{
    for (size_t i = 0; i < palette.size(); ++i)
        palette256[i] = {palette[i].r, palette[i].g, palette[i].b, palette[i].a};
}

PixelBuffer PixelsFromApi(int32_t width, int32_t height, PixelFormat format, const uint8_t *pixels, size_t stride)
{
    Require(format != kPxFmt_Undefined, "Unknown pixel format.");
    Require(width > 0 && height > 0, "The width and the height must be above zero.");
    Require(width <= 0x10000 && height <= 0x10000, "An image is at most 65536 pixels a side.");
    Require(pixels != nullptr, "No pixels.");
    PixelBuffer buffer(width, height, format);
    const size_t row = buffer.GetStride();
    Require(stride >= row, "The stride is less than a row's bytes.");
    for (int32_t y = 0; y < height; ++y)
        std::memcpy(buffer.GetLine(y), pixels + stride * y, row);
    return buffer;
}

} // namespace AgsNative

using AgsNative::GuardHandle;
using AgsNative::GuardResult;
using AgsNative::LastError;

extern "C"
{
    AGSN_API int agsn_api_version(void)
    {
        return GuardResult([] { return AGSN_API_VERSION; });
    }

    AGSN_API const char *agsn_ags_version(void)
    {
        return GuardHandle([]() -> const char * { return ACI_VERSION_STR; });
    }

    AGSN_API const char *agsn_last_error(void)
    {
        // The thread's own text: no lock, and it stays as the last call left it
        return LastError.c_str();
    }

    AGSN_API int agsn_test_throw(int32_t kind)
    {
        return GuardResult(
            [kind]() -> int
            {
                switch (kind)
                {
                case 1: throw std::runtime_error("a test of the guard");
                case 2: throw std::bad_alloc();
                case 3: throw 3;
                case 4:
                    quit("a test of quit()");
                    [[fallthrough]]; // had quit() returned, the test would see this kind's error
                default: throw Error(AGSN_E_INVALID_ARG, "Unknown kind %d.", kind);
                }
            });
    }

} // extern "C"
