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
#include <cstdio>
#include <limits>
#include <memory>

#include "platform/platform.h"
#if AGS_PLATFORM_OS_WINDOWS
#include "platform/windows/windows.h"
#endif
#include <SDL.h>

#include "debug/agseditordebugger.h"
#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "debug/debugmanager.h"
#include "debug/logfile.h"
#include "debug/memory_inspect.h"
#include "debug/messagebuffer.h"
#include "debug/out.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/script.h"
#include "game/world/room.h"
#include "main/config.h"
#include "main/game_run.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_services.h"
#include "platform/base/sys_main.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "util/common.h"
#include "util/memory_compat.h"
#include "util/path.h"
#include "util/string_utils.h"
#include "util/textstreamwriter.h"

using namespace AGS::Common;
using namespace AGS::Engine;


volatile int game_paused_in_debugger = 0;

#if AGS_PLATFORM_OS_WINDOWS

#include "platform/windows/debug/namedpipesagsdebugger.h"

HWND editor_window_handle = nullptr;

IAGSEditorDebugger *GetEditorDebugger(const char *instance_token)
{
    return new NamedPipesAGSDebugger(instance_token);
}

#endif

int eip_guinum, eip_guiobj;

void send_message_to_debugger(IAGSEditorDebugger *ide_debugger,
                              const std::vector<std::pair<String, String>> &tag_values, const String &command)
{
    String message =
        String::FromFormat(R"(<?xml version="1.0" encoding="UTF-8"?><Debugger Command="%s">)", command.GetCStr());
#if AGS_PLATFORM_OS_WINDOWS
    message.Append(String::FromFormat("  <EngineWindow>%" PRIdPTR "</EngineWindow> ",
                                      reinterpret_cast<intptr_t>(sys_win_get_window())));
#endif

    for (const auto &tag_value : tag_values)
    {
        message.AppendFmt("  <%s><![CDATA[%s]]></%s> ", tag_value.first.GetCStr(), tag_value.second.GetCStr(),
                          tag_value.first.GetCStr());
    }

    message.Append("</Debugger>\n");

    ide_debugger->SendMessageToEditor(message.GetCStr());
}

class DebuggerLogOutputTarget : public AGS::Common::IOutputHandler
{
public:
    DebuggerLogOutputTarget(IAGSEditorDebugger *ide_debugger) : _ideDebugger(ide_debugger) {};
    ~DebuggerLogOutputTarget() override {};

    void OnRegister() override
    {
        // do nothing
    }

    void PrintMessage(const DebugMessage &msg) override
    {
        assert(_ideDebugger);
        std::vector<std::pair<String, String>> log_info = {
            {"Text", msg.Text}, {"GroupID", StrUtil::IntToString(msg.GroupID)}, {"MTID", StrUtil::IntToString(msg.MT)}};
        send_message_to_debugger(_ideDebugger, log_info, "LOG");
    }

private:
    IAGSEditorDebugger *_ideDebugger = nullptr;
};

const String OutputFileID = "file";
const String OutputSystemID = "stdout";
const String OutputDebuggerLogID = "debugger";


// ----------------------------------------------------------------------------
// SDL log output
// ----------------------------------------------------------------------------

// SDL log priority names
static const char *SDL_priority[SDL_NUM_LOG_PRIORITIES] = {nullptr, "VERBOSE", "DEBUG",   "INFO",
                                                           "WARN",  "ERROR",   "CRITICAL"};
// SDL log category names
static const char *SDL_category[SDL_LOG_CATEGORY_RESERVED1] = {"APP",   "ERROR",  "SYSTEM", "AUDIO",
                                                               "VIDEO", "RENDER", "INPUT"};
// Conversion between SDL priorities and our MessageTypes
static MessageType SDL_to_MT[SDL_NUM_LOG_PRIORITIES] = {kDbgMsg_None, kDbgMsg_All,   kDbgMsg_Debug, kDbgMsg_Info,
                                                        kDbgMsg_Warn, kDbgMsg_Error, kDbgMsg_Alert};
// Print SDL message through our own log
void SDL_Log_Output(void * /*userdata*/, int category, SDL_LogPriority priority, const char *message)
{
    DbgMgr.Print(kDbgGroup_SDL, SDL_to_MT[priority],
                 String::FromFormat("%s: %s: %s", SDL_category[category], SDL_priority[priority], message));
}

// ----------------------------------------------------------------------------
// Log configuration
// ----------------------------------------------------------------------------

// Create a new log output by ID
static std::unique_ptr<IOutputHandler> create_log_output(const String &name, const String &dir = "",
                                                         const String &filename = "",
                                                         LogFile::OpenMode open_mode = LogFile::kLogFile_Overwrite)
{
    EngineServices &services = EngineServices::Current();
    if (name.CompareNoCase(OutputSystemID) == 0)
    {
        return services.Platform->GetStdOut();
    }
    else if (name.CompareNoCase(OutputFileID) == 0)
    {
        auto log_file = std::make_unique<LogFile>();
        String logfile_dir = dir;
        if (dir.IsEmpty())
        {
            FSLocation fs = services.Platform->GetAppOutputDirectory();
            CreateFSDirs(fs);
            logfile_dir = fs.FullDir;
        }
        else if (Path::IsRelativePath(dir) && services.Platform->IsLocalDirRestricted())
        {
            FSLocation fs = GetGameUserDataDir();
            CreateFSDirs(fs);
            logfile_dir = fs.FullDir;
        }
        String logfilename = filename.IsEmpty() ? "ags.log" : filename;
        String logfile_path = Path::ConcatPaths(logfile_dir, logfilename);
        if (!log_file->OpenFile(logfile_path, open_mode))
            return nullptr;
        return std::move(log_file);
    }
    else if (name.CompareNoCase(OutputDebuggerLogID) == 0 && services.Debug.EditorDebugger != nullptr)
    {
        return std::make_unique<DebuggerLogOutputTarget>(services.Debug.EditorDebugger);
    }
    return nullptr;
}

// Parses a string where each character defines a single log group; returns list of real group names.
std::vector<String> parse_log_multigroup(const String &group_str)
{
    std::vector<String> group_list;
    for (size_t i = 0; i < group_str.GetLength(); ++i)
    {
        switch (group_str[i])
        {
        case 'm': group_list.emplace_back("main"); break;
        case 'g': group_list.emplace_back("game"); break;
        case 's': group_list.emplace_back("script"); break;
        case 'c': group_list.emplace_back("sprcache"); break;
        case 'o': group_list.emplace_back("manobj"); break;
        case 'l': group_list.emplace_back("sdl"); break;
        case 'p': group_list.emplace_back("plugin"); break;
        }
    }
    return group_list;
}

MessageType get_messagetype_from_string(const String &option)
{
    if (option.CompareNoCase("all") == 0)
        return kDbgMsg_All;
    return StrUtil::ParseEnumAllowNum<MessageType>(
        option, CstrArr<kNumDbgMsg>{"", "alert", "fatal", "error", "warn", "info", "debug"}, kDbgMsg_None,
        kDbgMsg_None);
}

typedef std::pair<CommonDebugGroup, MessageType> DbgGroupOption;

static void apply_log_config(const ConfigTree &cfg, const String &log_id, bool def_enabled,
                             std::initializer_list<DbgGroupOption> def_opts)
{
    const String value = CfgReadString(cfg, "log", log_id);
    if (value.IsEmpty() && !def_enabled)
        return;

    // Setup message group filters
    MessageType def_verbosity = kDbgMsg_None;
    std::vector<std::pair<DebugGroupID, MessageType>> group_filters;
    if (value.IsEmpty() || value.CompareNoCase("default") == 0)
    {
        for (const auto &opt : def_opts)
            group_filters.push_back(std::make_pair(opt.first, opt.second));
    }
    else
    {
        const auto options = value.Split(',');
        for (const auto &opt : options)
        {
            String group_name = opt.LeftSection(':');
            MessageType message_type = kDbgMsg_All;
            if (opt.GetLength() >= group_name.GetLength() + 1)
            {
                String message_level = opt.Mid(group_name.GetLength() + 1);
                message_level.Trim();
                if (message_level.GetLength() > 0)
                    message_type = get_messagetype_from_string(message_level);
            }
            group_name.Trim();
            if (group_name.CompareNoCase("all") == 0 || group_name.IsEmpty())
            {
                def_verbosity = message_type;
            }
            else if (group_name[0u] != '+')
            {
                group_filters.push_back(std::make_pair(group_name, message_type));
            }
            else
            {
                const auto groups = parse_log_multigroup(group_name);
                for (const auto &g : groups)
                    group_filters.push_back(std::make_pair(g, message_type));
            }
        }
    }

    // Test if already registered, if not then try create it,
    // if it exists, then reset the filter settings
    if (DbgMgr.HasOutput(log_id))
    {
        DbgMgr.SetOutputFilters(log_id, def_verbosity, &group_filters);
    }
    else
    {
        String path = CfgReadString(cfg, "log", String::FromFormat("%s-path", log_id.GetCStr()));
        auto dbgout = create_log_output(log_id, path);
        if (!dbgout)
            return;
        DbgMgr.RegisterOutput(log_id, std::move(dbgout), def_verbosity, &group_filters);
    }
}

void init_debug(const ConfigTree &cfg, bool stderr_only)
{
    // Setup SDL output
    SDL_LogSetOutputFunction(SDL_Log_Output, nullptr);
    String sdl_log = CfgReadString(cfg, "log", "sdl");
    SDL_LogPriority priority = StrUtil::ParseEnumAllowNum<SDL_LogPriority>(
        sdl_log, CstrArr<SDL_NUM_LOG_PRIORITIES>{"all", "verbose", "debug", "info", "warn", "error", "critical"},
        static_cast<SDL_LogPriority>(0), SDL_LOG_PRIORITY_INFO);
    SDL_LogSetAllPriority(priority);

    // Init platform's stdout setting
    EngineServices::Current().Platform->SetOutputToErr(stderr_only);

    // Register outputs
    apply_debug_config(cfg, false);
}

void apply_debug_config(const ConfigTree &cfg, bool finalize)
{
    apply_log_config(cfg, OutputSystemID, /* defaults */ true,
                     {DbgGroupOption(kDbgGroup_Main, kDbgMsg_Info), DbgGroupOption(kDbgGroup_SDL, kDbgMsg_Info),
                      DbgGroupOption(kDbgGroup_Plugin, kDbgMsg_Info)});
    bool legacy_log_enabled = CfgReadBoolInt(cfg, "misc", "log", false);

    apply_log_config(cfg, OutputFileID,
                     /* defaults */
                     legacy_log_enabled,
                     {
                         DbgGroupOption(kDbgGroup_Main, kDbgMsg_All),
                         DbgGroupOption(kDbgGroup_SDL, kDbgMsg_Info),
                         DbgGroupOption(kDbgGroup_Plugin, kDbgMsg_Info),
                         DbgGroupOption(kDbgGroup_Game, kDbgMsg_Info),
                         DbgGroupOption(kDbgGroup_Script, kDbgMsg_All),
#if DEBUG_SPRITECACHE
                         DbgGroupOption(kDbgGroup_SprCache, kDbgMsg_All),
#else
                         DbgGroupOption(kDbgGroup_SprCache, kDbgMsg_Info),
#endif
#if DEBUG_MANAGED_OBJECTS
                         DbgGroupOption(kDbgGroup_ManObj, kDbgMsg_All),
#else
                         DbgGroupOption(kDbgGroup_ManObj, kDbgMsg_Info),
#endif
                     });

    // If the game was compiled in Debug mode *and* there's no regular file log,
    // then open "warnings.log" for printing script warnings. The configuration is applied before the game starts:
    // the option is the definition's (a restricted option, which the live options keep as it is).
    if (Game::Current().Def().Options[OPT_DEBUGMODE] != 0 && !DbgMgr.HasOutput(OutputFileID))
    {
        auto dbgout = create_log_output(OutputFileID, "./", "warnings.log", LogFile::kLogFile_OverwriteAtFirstMessage);
        if (dbgout)
        {
            std::vector<std::pair<DebugGroupID, MessageType>> group_filters;
            group_filters.push_back(std::make_pair(kDbgGroup_Game, kDbgMsg_Warn));
            group_filters.push_back(std::make_pair(kDbgGroup_Script, kDbgMsg_Warn));
            DbgMgr.RegisterOutput(OutputFileID, std::move(dbgout), kDbgMsg_None, &group_filters);
        }
    }

    // Engine -> editor logging
    if (EngineServices::Current().Debug.EditorDebuggingInitialized)
    {
        apply_log_config(cfg, OutputDebuggerLogID, false, {});
    }

    // We don't need message buffer beyond this point
    if (finalize)
        DbgMgr.StopMessageBuffering();
}

void shutdown_debug()
{
    // Shutdown output subsystem
    DbgMgr.UnregisterAll();
}

void debug_script_event(MessageType mt, const String &msg)
{
    Game &game = Game::Current();
    String location;
    if (game.DisplayedRoom >= 0)
        location.AppendFmt("(room:%d)", game.DisplayedRoom);
    // Generate the full log message, prepending current script location
    if (scriptExecutor && scriptExecutor->GetRunningScript())
    {
        const auto &script_name = scriptExecutor->GetRunningScript()->GetSectionOrScriptName(scriptExecutor->GetPC());
        script_name.IsEmpty() ? location.AppendFmt("[?:%d]", currentline)
                              : location.AppendFmt("[%s:%d]", script_name.GetCStr(), currentline);
    }

    static const char *msgtype[kNumDbgMsg] = {"", "[ALERT]", "[FATAL]", "[ERROR]", "[WARN]", "", ""};
    Debug::Printf(kDbgGroup_Game, mt, "%s%s %s", location.GetCStr(), msgtype[mt], msg.GetCStr());

    // A (possibly) temporary solution to making script errors stand out more to the game developer or testers:
    // if the game is compiled in debug mode, then quit on script error events.
    if (game.Options[OPT_DEBUGMODE])
    {
        if (mt == kDbgMsg_Error || mt == kDbgMsg_Fatal)
        {
            // Report as a game error (using '!')
            quitprintf("!%s", msg.GetCStr());
        }
    }
}


struct Breakpoint
{
    char scriptName[80]{};
    int lineNumber = 0;
};

std::vector<Breakpoint> breakpoints;

bool send_state_to_debugger(const String &msg, const String &error_message)
{
    // Get either saved callstack from a script error, or current execution point
    String call_stack = (!error_message.IsEmpty() && cc_has_error()) ? cc_get_error().CallStack : cc_get_callstack();
    if (call_stack.IsEmpty())
        return false;

    std::vector<std::pair<String, String>> script_info = {{"ScriptState", call_stack}};

    if (!error_message.IsEmpty())
    {
        script_info.emplace_back("ErrorMessage", error_message);
    }

    send_message_to_debugger(EngineServices::Current().Debug.EditorDebugger, script_info, msg);
    return true;
}

bool send_state_to_debugger(const char *msg)
{
    return send_state_to_debugger(String(msg), String());
}

bool init_editor_debugging(const ConfigTree &cfg)
{
    EngineServices &services = EngineServices::Current();
#if AGS_PLATFORM_OS_WINDOWS
    services.Debug.EditorDebugger = GetEditorDebugger(services.Debug.EditorDebuggerInstanceToken);
#else
    // Editor isn't ported yet
    services.Debug.EditorDebugger = nullptr;
#endif

    if (services.Debug.EditorDebugger == nullptr)
        quit("editor_debugger is NULL but debugger enabled");

    if (services.Debug.EditorDebugger->Initialize())
    {
        services.Debug.EditorDebuggingInitialized = 1;

        // Wait for the editor to send the initial breakpoints
        // and then its READY message
        while (check_for_messages_from_debugger() != kDbgResponse_Ready)
        {
            services.Platform->Delay(10);
        }

        send_state_to_debugger("START");
        Debug::Printf(kDbgMsg_Info, "External debugger initialized");
        // Create and configure engine->editor log output
        apply_log_config(cfg, OutputDebuggerLogID, false, {});
        return true;
    }

    Debug::Printf(kDbgMsg_Error, "Failed to initialize external debugger");
    return false;
}

DebuggerResponse check_for_messages_from_debugger()
{
    EngineServices &services = EngineServices::Current();
    if (services.Debug.EditorDebugger->IsMessageAvailable())
    {
        char *msg = services.Debug.EditorDebugger->GetNextMessage();
        if (msg == nullptr)
        {
            return kDbgResponse_Empty;
        }

        if (strncmp(msg, "<Engine Command=\"", 17) != 0)
        {
            Debug::Printf(kDbgMsg_Warn, "Debugger: faulty message received:");
            Debug::Printf(kDbgMsg_Warn, "Debugger: %s", msg);
            free(msg);
            return kDbgResponse_Empty;
        }

        const char *msg_ptr = &msg[17];
        DebuggerResponse response = kDbgResponse_Ok;

        if (strncmp(msg_ptr, "START", 5) == 0)
        {
#if AGS_PLATFORM_OS_WINDOWS
            const char *window_handle = strstr(msg_ptr, "EditorWindow") + 14;
            editor_window_handle = reinterpret_cast<HWND>(atoi(window_handle));
#endif
            Debug::Printf(kDbgMsg_Info, "Debugger: session start");
        }
        else if (strncmp(msg_ptr, "READY", 5) == 0)
        {
            response = kDbgResponse_Ready;
        }
        else if ((strncmp(msg_ptr, "SETBREAK", 8) == 0) || (strncmp(msg_ptr, "DELBREAK", 8) == 0))
        {
            bool is_delete = (msg_ptr[0] == 'D');
            // Format:  SETBREAK $scriptname$lineNumber$
            msg_ptr += 10;
            char script_name_buf[sizeof(Breakpoint::scriptName)]{};
            for (size_t i = 0; msg_ptr[0] != '$'; ++msg_ptr, ++i)
            {
                if (i < sizeof(script_name_buf) - 1)
                    script_name_buf[i] = msg_ptr[0];
            }
            msg_ptr++;

            int line_number = atoi(msg_ptr);

            if (is_delete)
            {
                for (size_t i = 0; i < breakpoints.size(); ++i)
                {
                    if ((breakpoints[i].lineNumber == line_number) &&
                        (strcmp(breakpoints[i].scriptName, script_name_buf) == 0))
                    {
                        Debug::Printf("Debugger: breakpoint del at %s : %d", script_name_buf, line_number);
                        breakpoints.erase(breakpoints.begin() + i);
                        break;
                    }
                }
            }
            else
            {
                Breakpoint bp;
                snprintf(bp.scriptName, sizeof(Breakpoint::scriptName), "%s", script_name_buf);
                bp.lineNumber = line_number;
                breakpoints.push_back(bp);
                Debug::Printf("Debugger: breakpoint set at %s : %d", script_name_buf, line_number);
            }
        }
        else if (strncmp(msg_ptr, "RESUME", 6) == 0)
        {
            Debug::Printf("Debugger: resume engine");
            game_paused_in_debugger = 0;
            response = kDbgResponse_Resume;
        }
        else if (strncmp(msg_ptr, "STEP", 4) == 0)
        {
            Debug::Printf("Debugger: step script");
            game_paused_in_debugger = 0;
            services.Debug.BreakOnNextScriptStep = 1;
            response = kDbgResponse_Step;
        }
        else if (strncmp(msg_ptr, "EXIT", 4) == 0)
        {
            Debug::Printf(kDbgMsg_Info, "Debugger: shutdown engine");
            services.WantExit = true;
            services.AbortEngine = true;
            services.CheckDynamicSpritesAtExit = 0;
            response = kDbgResponse_Exit;
        }
        else if (strncmp(msg_ptr, "GETVAR", 6) == 0)
        {
            // Format:  GETMEM $requestID$variableChain$
            const char *req_id_str = strstr(msg_ptr + 6, "$");
            if (!req_id_str)
            {
                free(msg);
                return kDbgResponse_Empty;
            }
            const char *var_ref_str = strstr(req_id_str + 1, "$");
            if (!var_ref_str)
            {
                free(msg);
                return kDbgResponse_Empty;
            }
            const char *end_str = strstr(var_ref_str + 1, "$");
            if (!end_str)
            {
                free(msg);
                return kDbgResponse_Empty;
            }

            String req_id(req_id_str + 1, var_ref_str - req_id_str - 1);
            String var_ref(var_ref_str + 1, end_str - var_ref_str - 1);
            MemoryInspect::VariableInfo var_info;
            HError err = MemoryInspect::QueryScriptVariableInContext(scriptExecutor.get(), var_ref, var_info);
            std::vector<std::pair<String, String>> values;
            values.push_back(std::make_pair("ReqID", req_id));
            if (err)
            {
                values.push_back(std::make_pair("Type", var_info.TypeName));
                values.push_back(std::make_pair("Hint", var_info.TypeHint));
                values.push_back(std::make_pair("Value", var_info.Value));
            }
            else
            {
                values.push_back(std::make_pair("Error", err->FullMessage()));
            }
            send_message_to_debugger(services.Debug.EditorDebugger, values, "RECVVAR");
        }

        free(msg);
        return response;
    }

    return kDbgResponse_Empty;
}


bool send_exception_to_debugger(const char *qmsg)
{
#if AGS_PLATFORM_OS_WINDOWS
    EngineServices::Current().WantExit = false;
    // allow the editor to break with the error message
    if (editor_window_handle != nullptr)
        SetForegroundWindow(editor_window_handle);

    if (!send_state_to_debugger("ERROR", qmsg))
        return false;

    for (DebuggerResponse resp = check_for_messages_from_debugger();
         resp != kDbgResponse_Resume && resp != kDbgResponse_Exit && (!EngineServices::Current().WantExit);
         resp = check_for_messages_from_debugger())
    {
        EngineServices::Current().Platform->Delay(10);
    }
#else
    (void)qmsg;
#endif
    return true;
}


void break_into_debugger()
{
#if AGS_PLATFORM_OS_WINDOWS

    if (!send_state_to_debugger("BREAK"))
        return;

    if (editor_window_handle != nullptr)
        SetForegroundWindow(editor_window_handle);

    game_paused_in_debugger = 1;

    while (game_paused_in_debugger)
    {
        update_polled_stuff();
        EngineServices::Current().Platform->YieldCPU();
    }

#endif
}

int scrDebugWait = 0;

// allow LShift to single-step,  RShift to pause flow
void scriptDebugHook(ScriptExecutor *exec, int linenum)
{
    EngineServices &services = EngineServices::Current();
    if (!exec || !exec->GetRunningScript())
    {
        return; // not inside script
    }

    if (services.PluginsWantingDebugHooks > 0)
    {
        // a plugin is handling the debugging
        String script_name = exec->GetRunningScript()->GetScriptName();
        pl_run_plugin_debug_hooks(script_name.GetCStr(), linenum);
        return;
    }

    // no plugin, use built-in debugger
    if (services.Debug.BreakOnNextScriptStep)
    {
        services.Debug.BreakOnNextScriptStep = 0;
        break_into_debugger();
        return;
    }

    String section_name = exec->GetRunningScript()->GetSectionName(exec->GetPC());
    for (const auto &breakpoint : breakpoints)
    {
        if ((breakpoint.lineNumber == linenum) && (section_name.Compare(breakpoint.scriptName) == 0))
        {
            break_into_debugger();
            break;
        }
    }
}

int scrlockWasDown = 0;

void check_debug_keys()
{
    if (Game::Current().Play.DebugMode)
    {
        // do the run-time script debugging

        const Uint8 *keyboard_state = SDL_GetKeyboardState(nullptr);
        if ((!keyboard_state[SDL_SCANCODE_SCROLLLOCK]) && (scrlockWasDown))
            scrlockWasDown = 0;
        else if ((keyboard_state[SDL_SCANCODE_SCROLLLOCK]) && (!scrlockWasDown))
        {
            EngineServices::Current().Debug.BreakOnNextScriptStep = 1;
            scrlockWasDown = 1;
        }
    }
}
