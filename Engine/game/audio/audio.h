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

#include <array>
#include <memory>

#include "game/audio_clip_def.h"
#include "game/common_defines.h"
#include "game/dynobj/script_objects.h"
#include "media/audio/audiodefines.h"
#include "media/audio/soundclip.h"
#include "util/string.h"
#include "util/time_util.h"

struct AudioClipTypeDef;
// The engine's audio clip type; an alias of its definition until it holds more (PLAN.md 5.1a step 3)
using AudioClipType = AudioClipTypeDef;

class Game;

class AudioChans
{
public:
    // Gets a clip from the channel
    static SoundClip *GetChannel(int index);
    // Gets a clip from the channel but only if it's in playback state
    static SoundClip *GetChannelIfPlaying(int index);
    // Assign new clip to the channel
    static SoundClip *SetChannel(int index, std::unique_ptr<SoundClip> &&playback);
    // Move clip from one channel to another, clearing the first channel
    static SoundClip *MoveChannel(int to, int from);
    // Deletes any clip and frees the channel
    static void DeleteClipOnChannel(int index);

    // Tells if channel has got a clip; does not care about its state
    static inline bool ChannelHasClip(int index) { return GetChannel(index) != nullptr; }
    // Tells if channel has got a clip and clip is in playback state
    static inline bool ChannelIsPlaying(int index) { return GetChannelIfPlaying(index) != nullptr; }

private:
    AudioChans() = delete;
    ~AudioChans() = delete;
};

// Helper struct, pairing audio clip and playback setting overrides. The playback reads only the clip's definition (its
// file, type, defaults and id): a game's clip (Game::AudioClips) or a clip made for one playback (voice speech).
struct AudioPlayback
{
    const AudioClipDef *Clip = nullptr;
    int AudioType = AUDIOTYPE_UNDEFINED;

    AudioPlayback() = default;
    AudioPlayback(const AudioClipDef *clip) : Clip(clip), AudioType(clip->Type) {}
    AudioPlayback(const AudioClipDef *clip, int audio_type) : Clip(clip), AudioType(audio_type) {}
};


void calculate_reserved_channel_count();
int get_playback_start_volume(const AudioPlayback &audio_playback);
void start_fading_in_new_track_if_applicable(int fade_in_channel, const AudioPlayback &audio_playback);
void stop_or_fade_out_channel(int fade_out_channel, int fade_in_channel = -1, const AudioPlayback &audio_playback = {});
std::unique_ptr<SoundClip> load_sound_clip(const AudioClipDef *audio_clip, bool repeat);
std::unique_ptr<SoundClip> load_sound_clip(const AGS::Common::String &filename, uint8_t bundle_type, bool repeat);
std::unique_ptr<SoundClip> load_sound_clip(const AudioPlayback &audio_playback, bool repeat);
ScriptAudioChannel *play_audio_clip_on_channel(const AudioClipDef *clip, int channel, int priority, int repeat,
                                               int from_offset = 0, std::unique_ptr<SoundClip> &&cached_clip = nullptr);
ScriptAudioChannel *play_sound_on_channel(std::unique_ptr<SoundClip> &&sound, int channel, int priority, int repeat,
                                          int from_offset);
ScriptAudioChannel *play_audio_clip_direct(const AudioPlayback &audio_playback, int channel, int priority, int repeat,
                                           int from_offset = 0, std::unique_ptr<SoundClip> &&cached_clip = nullptr);
void remove_clips_of_type_from_queue(int audio_type);
void update_queued_clips_volume(int audio_type, int new_vol);
// Checks if speech voice-over is currently playing, and reapply volume drop to all other active clips
void update_volume_drop_if_voiceover();
ScriptAudioChannel *play_audio_clip(const AudioClipDef *clip, int priority, int repeat, int from_offset = 0,
                                    bool queue_if_no_channel = false);
ScriptAudioChannel *play_audio_clip_by_index(int audio_clip_index);
ScriptAudioChannel *play_audio_clip(const AudioPlayback &audio_playback, int channel, int priority, int repeat,
                                    int from_offset = 0, bool queue_if_no_channel = false);
void stop_and_destroy_channel(int channel_id);

//=============================================================================

int get_volume_adjusted_for_distance(Game &game, int volume, int snd_x, int snd_y, int snd_max_dist);
void update_directional_sound_vol();
// Tells if the audio type is allowed to play with regards to current sound config
bool is_audiotype_allowed_to_play(AudioFileType type);
void stop_all_sound_and_music();
void shutdown_sound();

//=============================================================================

// add/remove the volume drop to the audio channels while speech is playing
void apply_volume_drop_modifier(bool apply_modifier);
// syncs logical audio channels with the audio backend state
void sync_audio_playback();
void update_audio_system_on_game_loop();

void cancel_scheduled_music_update();
void schedule_music_update_at(AGS::Engine::Clock::time_point);
void postpone_scheduled_music_update_by(std::chrono::milliseconds);

// Script function: tells whether the game has a separate music library (1 or 0)
int IsMusicVoxAvailable();
