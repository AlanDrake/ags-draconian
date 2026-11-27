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
// Basic types definition
//
//=============================================================================
#pragma once

#include <inttypes.h> // for PRI constants
#include <limits.h>   // for _WORDSIZE
#include <stddef.h>   // for size_t
#include <stdint.h>

#ifndef NULL
#define NULL nullptr
#endif

// Not all compilers have this. Added in clang and gcc followed
#ifndef __has_attribute
#define __has_attribute(x) 0
#endif

#ifndef FORCEINLINE
#ifdef _MSC_VER
#define FORCEINLINE __forceinline

#elif defined(__GNUC__) || __has_attribute(__always_inline__)
#define FORCEINLINE inline __attribute__((__always_inline__))

#else
#define FORCEINLINE inline

#endif
#endif

// A function that stays a call wherever it is used, whole-program optimisation included: for code that must not
// become part of a hot loop's function (it would take registers from the loop)
#ifndef NOINLINE
#ifdef _MSC_VER
#define NOINLINE __declspec(noinline)

#elif defined(__GNUC__) || __has_attribute(__noinline__)
#define NOINLINE __attribute__((__noinline__))

#else
#define NOINLINE

#endif
#endif

// Format compile time guard for printf style variadic functions in AGS
//
// NOTE: always mark the format string with AGS_FORMAT_ARG.
//
// static and free function: fmt is the Nth parameter, counting from 1, and "..." must immediately follow it.
//   void quitprintf(AGS_FORMAT_STRING_ARG const char *fmt, ...) AGS_FORMAT_STRING(1);
//
// - va_list overload: use the _V variant.
//   void FormatV(AGS_FORMAT_STRING_ARG const char *fcstr, va_list argptr) AGS_FORMAT_STRING_V(1);
//
// Non-static member function: use the OBJECT variant.
//   void Format(AGS_FORMAT_STRING_ARG const char *fcstr, ...) AGS_FORMAT_STRING_OBJECT(1);
//   void FormatV(AGS_FORMAT_STRING_ARG const char *fcstr, va_list argptr) AGS_FORMAT_STRING_OBJECT_V(1);
//
#if !defined(AGS_DISABLE_FORMAT_MACRO) && (defined(__GNUC__) || defined(__clang__))
// see https://stackoverflow.com/questions/79973899/mingw-w64-produces-warning-for-own-function-using-attribute-format-when
#if defined(__MINGW32__) || defined(__MINGW64__)
#include <stdio.h>
#define AGS_PRINTF_ARCHETYPE __MINGW_PRINTF_FORMAT
#else
#define AGS_PRINTF_ARCHETYPE printf
#endif

// fmt_idx: 1-based index of the format parameter
#define AGS_FORMAT_STRING(fmt_idx) __attribute__((format(AGS_PRINTF_ARCHETYPE, fmt_idx, fmt_idx + 1)))
// Same, but for va_list overloads: no variadic args to count.
#define AGS_FORMAT_STRING_V(fmt_idx) __attribute__((format(AGS_PRINTF_ARCHETYPE, fmt_idx, 0)))

// "this" is index 1 for non-static member functions, so we add 1 there.
#define AGS_FORMAT_STRING_OBJECT(fmt_idx)   __attribute__((format(AGS_PRINTF_ARCHETYPE, fmt_idx + 1, fmt_idx + 2)))
#define AGS_FORMAT_STRING_OBJECT_V(fmt_idx) __attribute__((format(AGS_PRINTF_ARCHETYPE, fmt_idx + 1, 0)))

#define AGS_FORMAT_STRING_ARG
#elif !defined(AGS_DISABLE_FORMAT_MACRO) && (defined(_MSC_VER) && (_MSC_VER >= 1600)) // VS 2010+
#include <sal.h>
#define AGS_FORMAT_STRING(fmt_idx)
#define AGS_FORMAT_STRING_V(fmt_idx)
#define AGS_FORMAT_STRING_OBJECT(fmt_idx)
#define AGS_FORMAT_STRING_OBJECT_V(fmt_idx)
#define AGS_FORMAT_STRING_ARG _Printf_format_string_
#else
#define AGS_FORMAT_STRING(fmt_idx)
#define AGS_FORMAT_STRING_V(fmt_idx)
#define AGS_FORMAT_STRING_OBJECT(fmt_idx)
#define AGS_FORMAT_STRING_OBJECT_V(fmt_idx)
#define AGS_FORMAT_STRING_ARG
#endif

// Stream offset type
typedef int64_t soff_t;

typedef int32_t fixed_t; // fixed point type
// FIXME: this typedef is used inconsistently throughout the engine code,
// because of a planning mistake during code refactor. Sometimes it's used
// to mean "color property" (which holds "color index"), and sometimes
// it's used to mean "resolved bitmap color", which holds RGB in bitmap's
// compatible format. We must fix this, clarify the purpose of this type,
// choose to use it for one of those meanings only. Use either "int" or
// a new distinct type for another case.
typedef int32_t color_t; // AGS color number type (meaning depends on game's setting)

#if defined(__cplusplus) // this header is compiled as C too
// Integers that may be stored at any address. Reading or writing one through a pointer is defined
// where a pointer to int16_t, int32_t or int64_t needs an aligned address, and is the same plain
// load or store.
#if defined(_MSC_VER) && !defined(__clang__)
#if defined(_M_IX86)
// x86 has no alignment requirement and MSVC rejects __unaligned for it (C4235),
// as UNALIGNED of the Windows SDK is empty there
using UnalignedInt16 = int16_t;
using UnalignedInt32 = int32_t;
using UnalignedInt64 = int64_t;
#else
using UnalignedInt16 = __unaligned int16_t;
using UnalignedInt32 = __unaligned int32_t;
using UnalignedInt64 = __unaligned int64_t;
#endif
#else
// GCC and Clang; may_alias because they are read from buffers of other types
using UnalignedInt16 __attribute__((aligned(1), may_alias)) = int16_t;
using UnalignedInt32 __attribute__((aligned(1), may_alias)) = int32_t;
using UnalignedInt64 __attribute__((aligned(1), may_alias)) = int64_t;
static_assert(alignof(UnalignedInt16) == 1 && alignof(UnalignedInt32) == 1 && alignof(UnalignedInt64) == 1,
              "the compiler ignored __attribute__((aligned(1)))");
#endif
#endif // __cplusplus

// TODO: use distinct fixed point class
enum
{
    kShift = 16,
    kUnit = 1 << kShift
};
