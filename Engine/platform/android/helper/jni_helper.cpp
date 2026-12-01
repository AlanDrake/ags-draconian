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

#if AGS_PLATFORM_OS_ANDROID
#include <jni.h>

#include "game/main_game_file.h"

using namespace AGS::Common;

extern "C" JNIEXPORT jstring JNICALL
Java_uk_co_adventuregamestudio_runtime_NativeHelper_findGameDataInDirectory(JNIEnv *env, jobject object, jstring path)
{
    auto cpath = env->GetStringUTFChars(path, nullptr);
    auto result_str = FindGameData(cpath);
    env->ReleaseStringUTFChars(path, cpath);

    if (result_str.IsEmpty())
        return nullptr;
    return env->NewStringUTF(result_str.GetCStr());
}

#endif // AGS_PLATFORM_OS_ANDROID
