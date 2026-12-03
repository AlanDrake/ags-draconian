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
//
//
//
//=============================================================================
#pragma once

#include "game/dynobj/script_objects.h"

class AudioClip;

int AudioChannel_GetID(ScriptAudioChannel *channel);
int AudioChannel_GetIsPlaying(ScriptAudioChannel *channel);
int AudioChannel_GetPanning(ScriptAudioChannel *channel);
void AudioChannel_SetPanning(ScriptAudioChannel *channel, int new_panning);
AudioClip *AudioChannel_GetPlayingClip(ScriptAudioChannel *channel);
int AudioChannel_GetPlayingType(ScriptAudioChannel *channel);
int AudioChannel_GetPosition(ScriptAudioChannel *channel);
int AudioChannel_GetPositionMs(ScriptAudioChannel *channel);
int AudioChannel_GetLengthMs(ScriptAudioChannel *channel);
int AudioChannel_GetVolume(ScriptAudioChannel *channel);
int AudioChannel_SetVolume(ScriptAudioChannel *channel, int new_volume);
void AudioChannel_Stop(ScriptAudioChannel *channel);
void AudioChannel_Seek(ScriptAudioChannel *channel, int new_position);
void AudioChannel_SeekMs(ScriptAudioChannel *channel, int new_position);
void AudioChannel_SetRoomLocation(ScriptAudioChannel *channel, int x, int y, int max_distance);

// Script API: AudioChannel::get_IsPaused
bool AudioChannel_GetIsPaused(ScriptAudioChannel *channel);

// Script API: AudioChannel::get_Speed
int AudioChannel_GetSpeed(ScriptAudioChannel *channel);

// Script API: AudioChannel::set_Speed, AudioChannel::SetSpeed^1
void AudioChannel_SetSpeed(ScriptAudioChannel *channel, int new_speed);

// Script API: AudioChannel::Pause^0
void AudioChannel_Pause(ScriptAudioChannel *channel);

// Script API: AudioChannel::Resume^0
void AudioChannel_Resume(ScriptAudioChannel *channel);

// Script API: AudioChannel::SetRoomLocation^2
void AudioChannel_SetRoomLocation2(ScriptAudioChannel *channel, int x, int y);
