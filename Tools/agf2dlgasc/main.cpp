#include <cstdio>
#include <vector>

#include "data/agfreader.h"
#include "data/dialogscriptconv.h"
#include "util/cmdlineopts.h"
#include "util/file.h"
#include "util/stream.h"

using namespace AGS::Common;
using namespace AGS::Common::CmdLineOpts;
using namespace AGS::DataUtil;
namespace AGF = AGS::AGF;


static const char *HELP_STRING = "Usage: agf2dlgasc <in-game.agf> <out-dialog.asc>\n";

int main(int argc, char *argv[])
{
    printf("agf2dlgasc v0.1.0 - AGS game's dialog script generator\n"
           "Copyright (c) 2021 AGS Team and contributors\n");

    ParseResult cmdargs = Parse(InitProgramArgs(argc, argv), {});
    if (cmdargs.HelpRequested)
    {
        printf("%s\n", HELP_STRING);
        return 0; // display help and bail out
    }
    if (cmdargs.PosArgs.size() < 2)
    {
        printf("Error: not enough arguments\n");
        printf("%s\n", HELP_STRING);
        return -1;
    }

    const String &src = cmdargs.PosArgs[0];
    const String &dst = cmdargs.PosArgs[1];
    printf("Input game AGF: %s\n", src.GetCStr());
    printf("Output script body: %s\n", dst.GetCStr());

    //-----------------------------------------------------------------------//
    // Read Game.agf
    //-----------------------------------------------------------------------//
    AGF::AGFReader reader;
    HError err = reader.Open(src.GetCStr());
    if (!err)
    {
        printf("Error: failed to open source AGF:\n");
        printf("%s\n", err->FullMessage().GetCStr());
        return -1;
    }

    GameRef game_obj;
    AGF::ReadGameRef(game_obj, reader);
    // We need to query for separate dialog nodes, because ReadGameRef()
    // does not load dialog scripts; we'll have to do that on our own.
    AGF::Dialogs p_dialogs;
    std::vector<AGF::DocElem> dlg_elems;
    p_dialogs.GetAll(reader.GetGameRoot(), dlg_elems);

    //-----------------------------------------------------------------------//
    // Convert dialog scripts one by one and merge into the single script body
    //-----------------------------------------------------------------------//
    // There's a bunch of standard functions that are always prepended to the script
    String body = DialogScriptDefault;
    bool has_errors = false;
    // Now load dialogs one by one, convert and append
    for (size_t i = 0; i < game_obj.Dialogs.size(); ++i)
    {
        const DialogRef &dialog_obj = game_obj.Dialogs[i];
        AGF::DocElem dialog_el = dlg_elems[i];
        const String dialog_script = reader.ReadDialogScript(dialog_el);

        DialogScriptConverter conv(dialog_script, game_obj, dialog_obj);
        String script = conv.Convert();

        body.Append(String::FromFormat("%sDialog %d\"\n", NEW_SCRIPT_MARKER, dialog_obj.ID));
        // The messages name the dialog as the compiler names its script ("Dialog 3"), with the line
        // of the dialog script
        for (const auto &problem : conv.GetErrors())
        {
            printf("%s: at %s, line %zu : %s\n", problem.Error ? "Error" : "Warning", problem.ScriptName.GetCStr(),
                   problem.LineNumber, problem.Message.GetCStr());
            has_errors |= problem.Error;
        }
        body.Append(script);
    }
    // Every dialog is converted, so that one run reports the errors of all of them
    if (has_errors)
    {
        printf("There were conversion errors.\nStop.\n");
        return -1;
    }

    //-----------------------------------------------------------------------//
    // Write script body
    //-----------------------------------------------------------------------//
    auto out = File::CreateFile(dst);
    if (!out)
    {
        printf("Error: failed to open script header for writing.\n");
        return -1;
    }
    out->Write(body.GetCStr(), body.GetLength());
    printf("Script body written successfully.\nDone.\n");
    return 0;
}
