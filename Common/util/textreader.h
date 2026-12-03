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
// Specialized interface for reading plain text from the underlying source
//
//=============================================================================
#pragma once

#include "util/string.h"

namespace AGS
{
namespace Common
{

class TextReader
{
public:
    virtual ~TextReader() = default;

    virtual bool IsValid() const = 0;

    virtual char ReadChar() = 0;
    virtual String ReadString(size_t length) = 0;
    // The line break is consumed, and not a part of the result
    virtual String ReadLine() = 0;
    virtual String ReadAll() = 0;
};

} // namespace Common
} // namespace AGS
