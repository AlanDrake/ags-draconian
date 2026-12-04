#include <algorithm>
#include <cstdio>

#include "data/agfreader.h"
#include "data/data_file_writer.h"
#include "data/xml_fields.h"
#include "util/cmdlineopts.h"
#include "util/file.h"
#include "util/path.h"
#include "util/stdio_compat.h"
#include "util/string_compat.h"
#include "util/string_utils.h"

using namespace AGS::Common;
using namespace AGS::Common::CmdLineOpts;
using namespace AGS;

const char *HELP_STRING =
    //------------------------------------------------------------------------------|
    "Usage: agf2dta <INPUT-GAME.AGF> <OUTPUT-FILE.DAT>\n"
    "      Parses AGS project file INPUT-GAME.AGF and writes a compiled AGS game\n"
    "      data file (v3.x-4.x engines expect 'game28.dta' by default).\n"
    "Options:\n"
    "  --build-debug          writes a debug build, whatever the project's DebugMode\n"
    "  --build-release        writes a release build, whatever the project's DebugMode\n"
    "                         (wins over --build-debug); a release build leaves out\n"
    "                         the rooms marked Debug only\n"
    "  --strict               treat elements the tool does not know, and values it\n"
    "                         cannot read, as errors instead of warnings\n"
    "  -h, --help             Show this help message\n";

int main(int argc, char *argv[])
{
    printf("agf2dta v0.1.0 - AGS game main data file build tool\n"
           "Copyright (c) 2026 AGS Team and contributors\n");
    ParseResult parse_result = Parse(InitProgramArgs(argc, argv), {});
    if (parse_result.HelpRequested)
    {
        printf("%s\n", HELP_STRING);
        return 0;
    }
    if (parse_result.PosArgs.size() < 2)
    {
        printf("Error: not enough arguments\n");
        printf("%s\n", HELP_STRING);
        return -1;
    }

    const String &src_agf = parse_result.PosArgs[0];
    const String &out_file = parse_result.PosArgs[1];

    printf("Input game AGF: %s\n", src_agf.GetCStr());
    printf("Output dat file: %s\n", out_file.GetCStr());

    //-----------------------------------------------------------------------//
    // validate inputs
    //-----------------------------------------------------------------------//
    if (!File::IsFile(src_agf))
    {
        printf("Error: input game file '%s' not found.\n", src_agf.GetCStr());
        return -1;
    }

    //-----------------------------------------------------------------------//
    // Read Game.agf
    //-----------------------------------------------------------------------//
    AGF::AGFReader reader;
    const HError err = reader.Open(src_agf.GetCStr());
    if (!err)
    {
        printf("Error: failed to open source AGF:\n");
        printf("%s\n", err->FullMessage().GetCStr());
        return -1;
    }

    DataUtil::GameData game{};
    AGF::XmlProblems::Clear();
    AGF::ReadGameData(game, reader);
    const bool strict = parse_result.Opt.count("--strict") > 0;
    for (const String &problem : AGF::XmlProblems::Get())
        printf("%s: %s\n", strict ? "Error" : "Warning", problem.GetCStr());
    if (strict && !AGF::XmlProblems::Get().empty())
        return -1;

    DataUtil::ApplyBuildMode(game.Settings, parse_result.Opt.count("--build-debug") > 0,
                             parse_result.Opt.count("--build-release") > 0);
    const HError start_err = DataUtil::CheckPlayerRoomInBuild(game);
    if (!start_err)
    {
        printf("Error: %s\n", start_err->FullMessage().GetCStr());
        return -1;
    }

    //-----------------------------------------------------------------------//
    // Write main game data file to game28.dta
    //-----------------------------------------------------------------------//
    std::unique_ptr<Stream> out = File::CreateFile(out_file);
    if (!out)
    {
        printf("Error: unable to create output file '%s'.\n", out_file.GetCStr());
        return -1;
    }

    HError write_err = DataUtil::WriteGameData28(game, std::move(out));
    if (!write_err)
    {
        printf("Error: failed to write game data:\n");
        printf("%s\n", write_err->FullMessage().GetCStr());
        return -1;
    }

    printf("Game main data file(s) written successfully.\nDone.\n");
    return 0;
}
