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
#include "platform/platform.h"

#if AGS_PLATFORM_OS_WINDOWS
#include <cstdio> // sprintf

#include "platform/windows/debug/namedpipesagsdebugger.h"
#include "util/stdio_compat.h"

void NamedPipesAGSDebugger::SendAcknowledgement()
{
    DWORD bytes_written;
    WriteFile(_hPipeSending, "MSGACK", 6, &bytes_written, nullptr);
}


NamedPipesAGSDebugger::NamedPipesAGSDebugger(const char *instance_token)
{
    _hPipeSending = nullptr;
    _hPipeReading = nullptr;
    _instanceToken = instance_token;
}

bool NamedPipesAGSDebugger::Initialize()
{
    // can't use a single duplex pipe as it was deadlocking
    char pipe_name[MAX_PATH_SZ];
    WCHAR wide_pipe_name[MAX_PATH_SZ];
    snprintf(pipe_name, MAX_PATH_SZ, "\\\\.\\pipe\\AGSEditorDebuggerGameToEd%s", _instanceToken);
    MultiByteToWideChar(CP_UTF8, 0, pipe_name, -1, wide_pipe_name, MAX_PATH_SZ);
    _hPipeSending = CreateFileW(wide_pipe_name, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);

    snprintf(pipe_name, MAX_PATH_SZ, "\\\\.\\pipe\\AGSEditorDebuggerEdToGame%s", _instanceToken);
    MultiByteToWideChar(CP_UTF8, 0, pipe_name, -1, wide_pipe_name, MAX_PATH_SZ);
    _hPipeReading = CreateFileW(wide_pipe_name, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);

    if ((_hPipeReading == INVALID_HANDLE_VALUE) || (_hPipeSending == INVALID_HANDLE_VALUE))
        return false;

    return true;
}

void NamedPipesAGSDebugger::Shutdown()
{
    if (_hPipeReading != nullptr)
    {
        CloseHandle(_hPipeReading);
        CloseHandle(_hPipeSending);
        _hPipeReading = nullptr;
    }
}

bool NamedPipesAGSDebugger::SendMessageToEditor(const char *message)
{
    DWORD bytes_written;
    return (WriteFile(_hPipeSending, message, strlen(message), &bytes_written, nullptr) != 0);
}

bool NamedPipesAGSDebugger::IsMessageAvailable()
{
    DWORD bytes_available = 0;
    PeekNamedPipe(_hPipeReading, nullptr, 0, nullptr, &bytes_available, nullptr);

    return (bytes_available > 0);
}

char *NamedPipesAGSDebugger::GetNextMessage()
{
    DWORD bytes_available = 0;
    PeekNamedPipe(_hPipeReading, nullptr, 0, nullptr, &bytes_available, nullptr);

    if (bytes_available > 0)
    {
        char *buffer = static_cast<char *>(malloc(bytes_available + 1));
        DWORD bytes_read = 0;
        ReadFile(_hPipeReading, buffer, bytes_available, &bytes_read, nullptr);
        buffer[bytes_read] = 0;

        SendAcknowledgement();
        return buffer;
    }
    else
    {
        return nullptr;
    }
}

#endif // AGS_PLATFORM_OS_WINDOWS
