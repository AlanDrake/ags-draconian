#pragma once

#include "plugin/agsplugin.h"

namespace agsflashlight
{
void AGS_EngineStartup(IAGSEngine *engine_api);
void AGS_EngineShutdown();
intptr_t AGS_EngineOnEvent(int event, intptr_t data);
int AGS_EngineDebugHook(const char *script_name, int line_num, int reserved);
void AGS_EngineInitGfx(const char *driver_id, void *data);
} // namespace agsflashlight
