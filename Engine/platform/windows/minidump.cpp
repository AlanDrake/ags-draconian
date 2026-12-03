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
#include "platform/windows/minidump.h"

#include "platform/platform.h"

#if AGS_PLATFORM_OS_WINDOWS && !AGS_PLATFORM_DEBUG
#define USE_CUSTOM_EXCEPTION_HANDLER
#endif

#ifdef USE_CUSTOM_EXCEPTION_HANDLER
#define UNICODE
#include <cstdio> // sprintf

#include <crtdbg.h>
#include <windows.h>

#include "platform/base/engine_services.h"

CONTEXT cpustate;
EXCEPTION_RECORD excinfo;
int miniDumpResultCode = 0;

typedef enum _MINIDUMP_TYPE
{
    MiniDumpNormal = 0x0000,
    MiniDumpWithDataSegs = 0x0001,
    MiniDumpWithFullMemory = 0x0002,
    MiniDumpWithHandleData = 0x0004,
    MiniDumpFilterMemory = 0x0008,
    MiniDumpScanMemory = 0x0010,
    MiniDumpWithUnloadedModules = 0x0020,
    MiniDumpWithIndirectlyReferencedMemory = 0x0040,
    MiniDumpFilterModulePaths = 0x0080,
    MiniDumpWithProcessThreadData = 0x0100,
    MiniDumpWithPrivateReadWriteMemory = 0x0200,
    MiniDumpWithoutOptionalData = 0x0400,
} MINIDUMP_TYPE;

typedef struct _MINIDUMP_EXCEPTION_INFORMATION
{
    DWORD ThreadId;
    PEXCEPTION_POINTERS ExceptionPointers;
    BOOL ClientPointers;
} MINIDUMP_EXCEPTION_INFORMATION, *PMINIDUMP_EXCEPTION_INFORMATION;

typedef BOOL(WINAPI *MINIDUMPWRITEDUMP)(HANDLE hProcess, DWORD ProcessId, HANDLE hFile, MINIDUMP_TYPE DumpType,
                                        CONST PMINIDUMP_EXCEPTION_INFORMATION ExceptionParam,
                                        CONST void *UserStreamParam, CONST void *CallbackParam);

MINIDUMPWRITEDUMP _MiniDumpWriteDump;


void CreateMiniDump(EXCEPTION_POINTERS *pep)
{
    HMODULE dll_handle = LoadLibrary(L"dbghelp.dll");
    if (dll_handle == nullptr)
    {
        miniDumpResultCode = 1;
        return;
    }

    _MiniDumpWriteDump = (MINIDUMPWRITEDUMP)GetProcAddress(dll_handle, "MiniDumpWriteDump");
    if (_MiniDumpWriteDump == nullptr)
    {
        FreeLibrary(dll_handle);
        miniDumpResultCode = 2;
        return;
    }

    char file_name[80];
    snprintf(file_name, sizeof(file_name), "CrashInfo.%s.dmp", EngineServices::Current().Version.LongString.GetCStr());
    HANDLE dump_file =
        CreateFileA(file_name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if ((dump_file != nullptr) && (dump_file != INVALID_HANDLE_VALUE))
    {
        MINIDUMP_EXCEPTION_INFORMATION mdei;

        mdei.ThreadId = GetCurrentThreadId();
        mdei.ExceptionPointers = pep;
        mdei.ClientPointers = FALSE;

        MINIDUMP_TYPE mdt = MiniDumpNormal; //MiniDumpWithPrivateReadWriteMemory;

        BOOL dump_written = _MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump_file, mdt,
                                               (pep != nullptr) ? &mdei : nullptr, nullptr, nullptr);

        if (!dump_written)
            miniDumpResultCode = 4;

        CloseHandle(dump_file);
    }
    else
        miniDumpResultCode = 3;

    FreeLibrary(dll_handle);
}

int CustomExceptionHandler(LPEXCEPTION_POINTERS exinfo)
{
    cpustate = exinfo->ContextRecord[0];
    excinfo = exinfo->ExceptionRecord[0];
    CreateMiniDump(exinfo);

    return EXCEPTION_EXECUTE_HANDLER;
}

#endif // USE_CUSTOM_EXCEPTION_HANDLER
