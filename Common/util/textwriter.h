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
// Specialized interface for writing plain text to the underlying source
//
//=============================================================================
#pragma once

#include "util/string.h"

namespace AGS
{
namespace Common
{

class TextWriter
{
public:
    virtual ~TextWriter() = default;

    virtual bool IsValid() const = 0;

    virtual void WriteChar(char c) = 0;
    // Without the null-terminator
    virtual void WriteString(const String &str) = 0;
    virtual void WriteLine(const String &str) = 0;
    // fmt is a printf format
    virtual void WriteFormat(AGS_FORMAT_STRING_ARG const char *fmt, ...) AGS_FORMAT_STRING_OBJECT(1) = 0;
    virtual void WriteLineFormat(AGS_FORMAT_STRING_ARG const char *fmt, ...) AGS_FORMAT_STRING_OBJECT(1) = 0;
    virtual void WriteLineBreak() = 0;

    // Does nothing by default
    virtual void Flush() { /* do nothing */ }
};

} // namespace Common
} // namespace AGS
