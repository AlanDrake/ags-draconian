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
#include "script/cc_common.h"

#include <cstdio>
#include <utility>

#include "util/string.h"

using namespace AGS::Common;

// FIXME: refactor, get rid of these global vars!
//
int ccCompOptions = 0;
// currently compiled or executed lin
int currentline = 0;
// name of currently compiling script or script section
std::string ccCurScriptName;

void ccSetOption(int option_bit, int enabled)
{
    if (enabled)
        ccCompOptions |= option_bit;
    else
        ccCompOptions &= ~option_bit;
}

int ccGetOption(int option_bit)
{
    if (ccCompOptions & option_bit)
        return 1;

    return 0;
}

// Returns current running script callstack as a human-readable text
extern String cc_get_callstack(int max_lines = INT_MAX);

static ScriptError ccError;

void cc_clear_error()
{
    ccError = ScriptError();
}

bool cc_has_error()
{
    return ccError.HasError;
}

const ScriptError &cc_get_error()
{
    return ccError;
}

String cc_get_err_callstack(int max_lines)
{
    return cc_has_error() ? ccError.CallStack : cc_get_callstack(max_lines);
}

void cc_error(AGS_FORMAT_STRING_ARG const char *description, ...)
{
    ccError.IsUserError = false;
    if (description[0] == '!')
    {
        ccError.IsUserError = true;
        description++;
    }

    va_list ap;
    va_start(ap, description);
    String message = String::FromFormatV(description, ap);
    va_end(ap);

    // TODO: because this global ccError is a global shared variable,
    // we have to use project-dependent function to format the final message
    ccError.ErrorString = cc_format_error(message);
    ccError.CallStack = cc_get_callstack();
    ccError.HasError = 1;
    ccError.Line = currentline;
}

void cc_error(const ScriptError &err)
{
    ccError = err;
}
