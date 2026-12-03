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

#include <functional>
#include <regex>
#include <vector>

#include "util/error.h"
#include "util/string.h"

namespace AGS
{
namespace DataUtil
{

using AGS::Common::HError;
using AGS::Common::String;

enum PatternType
{
    eInclude = 0,
    eExclude
};

struct Pattern
{
    PatternType Type;
    std::regex Regex;
    String OriginalPattern; // for debug purposes
    String RegexPattern;    // for debug purposes
};

HError CreatePatternList(const std::vector<String> pattern_desc, std::vector<Pattern> &patterns);

HError IncludeFiles(const std::vector<String> &input_files, std::vector<String> &output_files,
                    const String &include_pattern_file, bool verbose);
HError IncludeFiles(const std::vector<String> &input_files, std::vector<String> &output_files,
                    const std::vector<Pattern> &patterns, bool verbose);

// All operations are done without file reading (so it's easier to test)
HError MatchPatternPaths(const std::vector<String> &input_files, std::vector<String> &output_matches,
                         const std::vector<String> &pattern_desc);
HError MatchPatternPaths(const std::vector<String> &input_files, std::vector<String> &output_matches,
                         const std::vector<Pattern> &patterns);

class PatternMatch
{
public:
    PatternMatch(const std::vector<Pattern> &patterns) : _patterns(patterns) {}

    bool operator()(const String &item);

private:
    const std::vector<Pattern> &_patterns;
};

} // namespace DataUtil
} // namespace AGS
