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
#pragma once

#include "data/game_utils.h"
#include "util/string.h"

namespace AGS
{
namespace DataUtil
{

using AGS::Common::String;

String MakeGameAutoScriptHeader(const GameRef &game);
// Variable import declarations
String MakeVariablesScriptHeader(std::vector<Variable> &vars);
// Variable declarations and exports
String MakeVariablesScriptBody(std::vector<Variable> &vars);

} // namespace DataUtil
} // namespace AGS
