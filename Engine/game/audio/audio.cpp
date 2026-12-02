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
#include "game/audio/audio.h"

#include <cmath>
#include <cstdio>

#include "data/assetmanager.h"
#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "game/audio/audio_channel.h"
#include "game/audio/audio_clip.h"
#include "game/audio_clip_type_def.h"
#include "game/dialog/speech.h"
#include "game/dynobj/cc_audio_channel.h"
#include "game/dynobj/cc_audio_clip.h"
#include "game/file.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/room.h"
#include "main/game_run.h"
#include "media/audio/audio_core.h"
#include "media/audio/sound.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "platform/base/sys_main.h"
#include "platform/platform.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/script_runtime.h"
#include "util/common.h"
#include "util/path_helper.h"
#include "util/stream.h"
#include "util/timer.h"

using namespace AGS::Common;
using namespace AGS::Engine;

//-----------------------
//sound channel management

static std::array<std::unique_ptr<SoundClip>, TOTAL_AUDIO_CHANNELS> _channels;

SoundClip *AudioChans::GetChannel(int index)
{
    return _channels[index].get();
}

SoundClip *AudioChans::GetChannelIfPlaying(int index)
{
    auto *playback = _channels[index].get();
    return (playback != nullptr && playback->is_ready()) ? playback : nullptr;
}

SoundClip *AudioChans::SetChannel(int index, std::unique_ptr<SoundClip> &&playback)
{
    if ((playback != nullptr) && (_channels[index] != nullptr))
    {
        Debug::Printf(kDbgMsg_Warn, "WARNING: channel %d - clip overwritten", index);
    }
    _channels[index] = std::move(playback);
    return _channels[index].get();
}

SoundClip *AudioChans::MoveChannel(int to, int from)
{
    return SetChannel(to, std::move(_channels[from]));
}

void AudioChans::DeleteClipOnChannel(int index)
{
    _channels[index].reset();
}

int reserved_channel_count = 0;

void calculate_reserved_channel_count()
{
    Game &game = Game::Current();
    int reserved_channels = 0;
    for (size_t i = 0; i < game.AudioClipTypes.size(); i++)
    {
        reserved_channels += game.AudioClipTypes[i].ReservedChannels;
    }
    reserved_channel_count = reserved_channels;
}

int get_playback_start_volume(const AudioPlayback &audio_playback)
{
    Game &game = Game::Current();
    // Accoring to the existing rules, audio type's volume, if set at runtime,
    // will override the clip's own default volume.
    if (game.Play.DefaultAudioTypeVolumes[audio_playback.AudioType] >= 0)
        return game.Play.DefaultAudioTypeVolumes[audio_playback.AudioType];

    return audio_playback.Clip->DefaultVolume;
}

void start_fading_in_new_track_if_applicable(int fade_in_channel, const AudioPlayback &new_sound)
{
    Game &game = Game::Current();
    int crossfade_speed = game.AudioClipTypes[new_sound.AudioType].CrossfadeSpeed;
    if (crossfade_speed > 0)
    {
        game.Play.CrossfadeInVolumePerStep = crossfade_speed;
        game.Play.CrossfadeFinalVolumeIn = get_playback_start_volume(new_sound);
        game.Play.CrossfadingInChannel = fade_in_channel;
    }
}

static void move_track_to_crossfade_channel(int current_channel, int crossfade_speed, int fade_in_channel,
                                            const AudioPlayback &new_sound)
{
    Game &game = Game::Current();
    stop_and_destroy_channel(SPECIAL_CROSSFADE_CHANNEL);
    auto *cfade_clip = AudioChans::MoveChannel(SPECIAL_CROSSFADE_CHANNEL, current_channel);
    if (!cfade_clip)
        return;

    game.Play.CrossfadingOutChannel = SPECIAL_CROSSFADE_CHANNEL;
    game.Play.CrossfadeStep = 0;
    game.Play.CrossfadeInitialVolumeOut = cfade_clip->get_volume100();
    game.Play.CrossfadeOutVolumePerStep = crossfade_speed;

    game.Play.CrossfadingInChannel = fade_in_channel;
    if (new_sound.Clip)
    {
        start_fading_in_new_track_if_applicable(fade_in_channel, new_sound);
    }
}

// NOTE: this function assumes one of the user channels
void stop_or_fade_out_channel(int fade_out_channel, int fade_in_channel, const AudioPlayback &new_sound)
{
    Game &game = Game::Current();
    int play_atype = AudioChannel_GetPlayingType(&game.ScAudioChannels[fade_out_channel]);
    if ((game.Play.FastForward == 0) && // don't crossfade if skipping a cutscene
        (play_atype >= 0) && (game.AudioClipTypes[play_atype].CrossfadeSpeed > 0))
    {
        move_track_to_crossfade_channel(fade_out_channel, game.AudioClipTypes[play_atype].CrossfadeSpeed,
                                        fade_in_channel, new_sound);
    }
    else
    {
        stop_and_destroy_channel(fade_out_channel);
    }
}

static int find_free_audio_channel(const AudioPlayback &audio_playback, int priority, bool interrupt_equal_priority,
                                   bool for_queue = true)
{
    Game &game = Game::Current();
    int lowest_priority_so_far = 9999999;
    int lowest_priority_id = -1;
    int channel_to_use = -1;

    if (!interrupt_equal_priority)
        priority--;

    int start_at_channel = reserved_channel_count;
    int end_before_channel = game.GameChannelCount;

    if (game.AudioClipTypes[audio_playback.AudioType].ReservedChannels > 0)
    {
        start_at_channel = 0;
        for (int i = 0; i < audio_playback.AudioType; i++)
        {
            start_at_channel += game.AudioClipTypes[i].ReservedChannels;
        }
        // NOTE: we allow to place sound on a crossfade channel for backward compatibility,
        // but ONLY for the case of audio type with reserved channels (weird quirk).
        end_before_channel =
            std::min(game.CompatGameChannelCount,
                     start_at_channel + game.AudioClipTypes[audio_playback.AudioType].ReservedChannels);
    }

    for (int i = start_at_channel; i < end_before_channel; i++)
    {
        auto *playback = AudioChans::GetChannelIfPlaying(i);
        if (playback == nullptr)
        {
            channel_to_use = i;
            stop_and_destroy_channel(i);
            break;
        }
        if ((playback->priority < lowest_priority_so_far) && (playback->sourceClipType == audio_playback.AudioType))
        {
            lowest_priority_so_far = playback->priority;
            lowest_priority_id = i;
        }
        // NOTE: This is a "hack" for starting queued clips;
        // since having a new audio system (3.6.0 onwards), the audio timing
        // changed a little, and queued sounds have to start bit earlier
        // if we want them to sound seamless with the previous clips.
        // TODO: investigate better solutions? may require reimplementation of the sound queue.
        if (for_queue && (playback->sourceClipType == audio_playback.AudioType))
        { // try to start queued sounds 1 frame earlier
            const float trigger_pos = (1000.f / game.FramesPerSecond) * 1.f;
            if (playback->get_pos_ms() >= (playback->get_length_ms() - trigger_pos))
            {
                lowest_priority_so_far = priority;
                lowest_priority_id = i;
            }
        }
    }

    if ((channel_to_use < 0) && (lowest_priority_id >= 0) && (lowest_priority_so_far <= priority))
    {
        stop_or_fade_out_channel(lowest_priority_id, lowest_priority_id, audio_playback);
        channel_to_use = lowest_priority_id;
    }
    else if ((channel_to_use >= 0) && (game.Play.CrossfadingInChannel < 1))
    {
        start_fading_in_new_track_if_applicable(channel_to_use, audio_playback);
    }
    return channel_to_use;
}

bool is_audiotype_allowed_to_play(AudioFileType /*type*/)
{ // TODO: this is a remnant of an old audio logic, think this function over
    return EngineServices::Current().Config.AudioEnabled;
}

std::unique_ptr<SoundClip> load_sound_clip(const AudioPlayback &audio_playback, bool repeat)
{
    const AudioClipDef *audio_clip = audio_playback.Clip;
    if (!is_audiotype_allowed_to_play((AudioFileType)audio_clip->FileType))
        return nullptr;
    if (audio_clip->FileName.IsEmpty())
        return nullptr;

    AssetPath asset_name = get_audio_clip_assetpath(audio_clip->BundlingType, audio_clip->FileName);
    const char *ext = AudioClipDef::GetExtFromAudioFileType(audio_clip->FileType);

    std::unique_ptr<SoundClip> sound_clip = load_sound_clip(asset_name, ext, repeat);
    if (sound_clip != nullptr)
    {
        sound_clip->set_volume100(get_playback_start_volume(audio_playback));
        sound_clip->sourceClipID = audio_clip->ID;
        sound_clip->sourceClipType = audio_playback.AudioType;
        sound_clip->fileName = asset_name.Name;
        sound_clip->bundlingType = audio_clip->BundlingType;
    }
    return sound_clip;
}

std::unique_ptr<SoundClip> load_sound_clip(const String &filename, uint8_t bundle_type, bool repeat)
{
    AssetPath asset_name = get_audio_clip_assetpath(bundle_type, filename);
    std::unique_ptr<SoundClip> sound_clip = load_sound_clip(asset_name, nullptr, repeat);
    if (sound_clip != nullptr)
    {
        sound_clip->set_volume100(100);
        sound_clip->fileName = asset_name.Name;
        sound_clip->bundlingType = bundle_type;
    }
    return sound_clip;
}

std::unique_ptr<SoundClip> load_sound_clip(const AudioClipDef *audio_clip, bool repeat)
{
    return load_sound_clip(AudioPlayback(audio_clip), repeat);
}

static void audio_update_polled_stuff()
{
    Game &game = Game::Current();
    ///////////////////////////////////////////////////////////////////////////
    // Do crossfade
    game.Play.CrossfadeStep++;

    if (game.Play.CrossfadingOutChannel > 0 && !AudioChans::GetChannelIfPlaying(game.Play.CrossfadingOutChannel))
        game.Play.CrossfadingOutChannel = 0;

    if (game.Play.CrossfadingOutChannel > 0)
    {
        SoundClip *playback = AudioChans::GetChannel(game.Play.CrossfadingOutChannel);
        int new_volume = playback ? playback->get_volume100() - game.Play.CrossfadeOutVolumePerStep : 0;
        if (new_volume > 0)
        {
            playback->set_volume100(new_volume);
        }
        else
        {
            stop_and_destroy_channel(game.Play.CrossfadingOutChannel);
            game.Play.CrossfadingOutChannel = 0;
        }
    }

    if (game.Play.CrossfadingInChannel > 0 && !AudioChans::GetChannelIfPlaying(game.Play.CrossfadingInChannel))
        game.Play.CrossfadingInChannel = 0;

    if (game.Play.CrossfadingInChannel > 0)
    {
        SoundClip *playback = AudioChans::GetChannel(game.Play.CrossfadingInChannel);
        int new_volume = playback ? playback->get_volume100() + game.Play.CrossfadeInVolumePerStep : 0;
        if (new_volume > game.Play.CrossfadeFinalVolumeIn)
        {
            new_volume = game.Play.CrossfadeFinalVolumeIn;
        }

        playback->set_volume100(new_volume);

        if (new_volume >= game.Play.CrossfadeFinalVolumeIn)
        {
            game.Play.CrossfadingInChannel = 0;
        }
    }

    ///////////////////////////////////////////////////////////////////////////
    // Do audio queue
    if (game.Play.NewMusicQueueSize > 0)
    {
        for (int i = 0; i < game.Play.NewMusicQueueSize; i++)
        {
            const AudioClip *clip = &game.AudioClips[game.Play.NewMusicQueue[i].audioClipIndex];
            int channel = find_free_audio_channel(clip, clip->DefaultPriority, false, true);
            if (channel >= 0)
            {
                QueuedAudioItem item_to_play = std::move(game.Play.NewMusicQueue[i]);

                game.Play.NewMusicQueueSize--;
                for (int j = i; j < game.Play.NewMusicQueueSize; j++)
                {
                    game.Play.NewMusicQueue[j] = std::move(game.Play.NewMusicQueue[j + 1]);
                }

                play_audio_clip_on_channel(clip, channel, item_to_play.priority, item_to_play.repeat, 0,
                                           std::move(item_to_play.cachedClip));
                i--;
            }
        }
    }

    ///////////////////////////////////////////////////////////////////////////
    // Do non-blocking voice speech
    // NOTE: there's only one speech channel, therefore it's either blocking
    // or non-blocking at any given time. If it's changed, we'd need to keep
    // record of every channel, or keep a count of active channels.
    if (game.Play.IsNonBlockingVoiceSpeech())
    {
        if (!AudioChans::ChannelIsPlaying(SCHAN_SPEECH))
        {
            stop_voice_nonblocking();
        }
    }
}

// Applies a volume drop modifier to the clip, in accordance to its audio type
static void apply_volume_drop_to_clip(SoundClip *playback)
{
    int audio_type = playback->sourceClipType;
    playback->apply_volume_modifier(
        -(Game::Current().AudioClipTypes[audio_type].VolumeReductionWhileSpeechPlaying * 255 / 100));
}

static void queue_audio_clip_to_play(const AudioClipDef *clip, int priority, int repeat)
{
    Game &game = Game::Current();
    if (game.Play.NewMusicQueueSize >= MAX_QUEUED_MUSIC)
    {
        debug_script_log("Too many queued music, cannot add %s", clip->ScriptName.GetCStr());
        return;
    }

    std::unique_ptr<SoundClip> cached_clip = load_sound_clip(clip, (repeat != 0));
    if (cached_clip != nullptr)
    {
        game.Play.NewMusicQueue[game.Play.NewMusicQueueSize].audioClipIndex = clip->ID;
        game.Play.NewMusicQueue[game.Play.NewMusicQueueSize].priority = priority;
        game.Play.NewMusicQueue[game.Play.NewMusicQueueSize].repeat = (repeat != 0);
        game.Play.NewMusicQueue[game.Play.NewMusicQueueSize].cachedClip = std::move(cached_clip);
        game.Play.NewMusicQueueSize++;
    }
}

ScriptAudioChannel *play_audio_clip_on_channel(const AudioClipDef *clip, int channel, int priority, int repeat,
                                               int from_offset, std::unique_ptr<SoundClip> &&cached_clip)
{
    return play_audio_clip_direct(AudioPlayback(clip, clip->Type), channel, priority, repeat, from_offset,
                                  std::move(cached_clip));
}

ScriptAudioChannel *play_audio_clip_direct(const AudioPlayback &audio_playback, int channel, int priority, int repeat,
                                           int from_offset, std::unique_ptr<SoundClip> &&playback)
{
    Game &game = Game::Current();
    assert(audio_playback.Clip);
    assert(audio_playback.AudioType != AUDIOTYPE_UNDEFINED);

    if (playback == nullptr)
    {
        playback = load_sound_clip(audio_playback, (repeat) ? true : false);
    }
    if (playback == nullptr)
    {
        debug_script_log("AudioClip.Play: unable to load sound file");
        if (game.Play.CrossfadingInChannel == channel)
        {
            game.Play.CrossfadingInChannel = 0;
        }
        return nullptr;
    }
    playback->priority = priority;

    if (game.Play.CrossfadingInChannel == channel)
    {
        playback->set_volume100(0);
    }

    // Mute the audio clip if fast-forwarding the cutscene
    if (game.Play.FastForward)
    {
        playback->set_mute(true);

        // CHECKME!!
        // [IKM] According to the 3.2.1 logic the clip will restore
        // its value after cutscene, but only if originalVolAsPercentage
        // is not zeroed. Something I am not sure about: why does it
        // disable the clip under condition that there's more than one
        // channel for this audio type? It does not even check if
        // anything of this type is currently playing.
        if (game.AudioClipTypes[audio_playback.AudioType].ReservedChannels != 1)
            playback->set_volume100(0);
    }

    if (!playback->play_from(from_offset))
    {
        debug_script_log("AudioClip.Play: failed to play sound file");
        return nullptr;
    }

    // Apply volume drop if any speech voice-over is currently playing
    // NOTE: there is a confusing logic in sound clip classes, that they do not use
    // any modifiers when begin playing, therefore we must apply this only after
    // playback was started.
    if (!game.Play.FastForward && game.Play.HasSpeechVoice)
        apply_volume_drop_to_clip(playback.get());

    AudioChans::SetChannel(channel, std::move(playback));
    return &game.ScAudioChannels[channel];
}

ScriptAudioChannel *play_sound_on_channel(std::unique_ptr<SoundClip> &&sound, int channel, int priority, int repeat,
                                          int from_offset)
{
    if (sound->play_from(from_offset) == 0)
    {
        debug_script_log("Failed to play sound file %s", sound->fileName.GetCStr());
        return nullptr;
    }

    sound->repeat = repeat;
    sound->priority = priority;
    AudioChans::SetChannel(channel, std::move(sound));
    return &Game::Current().ScAudioChannels[channel];
}

void remove_clips_of_type_from_queue(int audio_type)
{
    Game &game = Game::Current();
    int i;
    for (i = 0; i < game.Play.NewMusicQueueSize; i++)
    {
        const AudioClip *clip = &game.AudioClips[game.Play.NewMusicQueue[i].audioClipIndex];
        if ((audio_type == SCR_NO_VALUE) || (clip->Type == audio_type))
        {
            game.Play.NewMusicQueueSize--;
            for (int j = i; j < game.Play.NewMusicQueueSize; j++)
                game.Play.NewMusicQueue[j] = std::move(game.Play.NewMusicQueue[j + 1]);
            i--;
        }
    }
}

void update_queued_clips_volume(int audio_type, int new_vol)
{
    Game &game = Game::Current();
    for (int i = 0; i < game.Play.NewMusicQueueSize; ++i)
    {
        // NOTE: if clip is uncached, the volume will be set from defaults when it is loaded
        SoundClip *playback = game.Play.NewMusicQueue[i].cachedClip.get();
        if (playback)
        {
            const AudioClip *clip = &game.AudioClips[game.Play.NewMusicQueue[i].audioClipIndex];
            if (clip->Type == audio_type)
                playback->set_volume100(new_vol);
        }
    }
}

ScriptAudioChannel *play_audio_clip_as_type(const AudioPlayback &audio_playback, int channel, int priority, int repeat,
                                            int from_offset, bool queue_if_no_channel)
{
    assert(audio_playback.Clip);
    assert(audio_playback.AudioType != AUDIOTYPE_UNDEFINED);

    const AudioClipDef *clip = audio_playback.Clip;

    if (!queue_if_no_channel)
        remove_clips_of_type_from_queue(audio_playback.AudioType);

    if (priority == SCR_NO_VALUE)
        priority = clip->DefaultPriority;
    if (repeat == SCR_NO_VALUE)
        repeat = clip->IsRepeatingByDefault != 0;

    if (channel < 0)
        channel = find_free_audio_channel(audio_playback, priority, !queue_if_no_channel, queue_if_no_channel);
    if (channel < 0)
    {
        if (queue_if_no_channel)
            queue_audio_clip_to_play(clip, priority, repeat);
        else
            debug_script_log("AudioClip.Play: no channels available to interrupt PRI:%d TYPE:%d", priority,
                             audio_playback.AudioType);

        return nullptr;
    }

    return play_audio_clip_direct(audio_playback, channel, priority, repeat, from_offset);
}

ScriptAudioChannel *play_audio_clip(const AudioClipDef *clip, int priority, int repeat, int from_offset,
                                    bool queue_if_no_channel)
{
    return play_audio_clip_as_type(AudioPlayback(clip, clip->Type), -1, priority, repeat, from_offset,
                                   queue_if_no_channel);
}

ScriptAudioChannel *play_audio_clip(const AudioPlayback &audio_playback, int channel, int priority, int repeat,
                                    int from_offset, bool queue_if_no_channel)
{
    return play_audio_clip_as_type(audio_playback, channel, priority, repeat, from_offset, queue_if_no_channel);
}

ScriptAudioChannel *play_audio_clip_by_index(int audio_clip_index)
{
    Game &game = Game::Current();
    if ((audio_clip_index >= 0) && ((size_t)audio_clip_index < game.AudioClips.size()))
        return AudioClip_Play(&game.AudioClips[audio_clip_index], SCR_NO_VALUE, SCR_NO_VALUE);
    else
        return nullptr;
}

void stop_and_destroy_channel(int channel_id)
{
    Game &game = Game::Current();
    if ((channel_id < 0) || (channel_id >= TOTAL_AUDIO_CHANNELS))
        quit("!StopChannel: invalid channel ID");

    AudioChans::DeleteClipOnChannel(channel_id);

    if (game.Play.CrossfadingInChannel == channel_id)
        game.Play.CrossfadingInChannel = 0;
    if (game.Play.CrossfadingOutChannel == channel_id)
        game.Play.CrossfadingOutChannel = 0;
    // don't update 'crossFading' here as it is updated in all the cross-fading functions.
}


int get_volume_adjusted_for_distance(Game &game, int volume, int snd_x, int snd_y, int snd_max_dist)
{
    int dist_x = game.PlayerChar->X - snd_x;
    int dist_y = game.PlayerChar->Y - snd_y;
    int dist = (int)::sqrt((double)(dist_x * dist_x + dist_y * dist_y));

    // if they're quite close, full volume
    int wanted_volume = volume;

    if (dist >= AMBIENCE_FULL_DIST)
    {
        // get the relative volume
        wanted_volume = ((dist - AMBIENCE_FULL_DIST) * volume) / snd_max_dist;
        // closer is louder
        wanted_volume = volume - wanted_volume;
    }

    return wanted_volume;
}

void update_directional_sound_vol()
{
    Game &game = Game::Current();
    for (int channel_id = NUM_SPEECH_CHANS; channel_id < game.GameChannelCount; channel_id++)
    {
        auto *playback = AudioChans::GetChannelIfPlaying(channel_id);
        if ((playback != nullptr) && (playback->xSource >= 0))
        {
            playback->apply_directional_modifier(
                get_volume_adjusted_for_distance(game, playback->get_volume255(), playback->xSource, playback->ySource,
                                                 playback->maximumPossibleDistanceAway) -
                playback->get_volume255());
        }
    }
}

void stop_all_sound_and_music()
{
    Game &game = Game::Current();
    stop_voice_nonblocking();
    for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
        stop_and_destroy_channel(i);
    // Sound queues
    for (int i = 0; i < MAX_QUEUED_MUSIC; ++i)
        game.Play.NewMusicQueue[i] = QueuedAudioItem();
}

void shutdown_sound()
{
    stop_all_sound_and_music(); // game logic
    audio_core_shutdown();      // audio core system
    soundcache_clear();         // clear cached data
    sys_audio_shutdown();       // backend; NOTE: sys_main will know if it's required
    EngineServices::Current().Config.AudioEnabled = false;
}


//=============================================================================
// Music update is scheduled when the voice speech stops;
// we do a small delay before reverting any volume adjustments
static bool music_update_scheduled = false;
static auto music_update_at = Clock::now();

void cancel_scheduled_music_update()
{
    music_update_scheduled = false;
}

void schedule_music_update_at(Clock::time_point at)
{
    music_update_scheduled = true;
    music_update_at = at;
}

void postpone_scheduled_music_update_by(std::chrono::milliseconds duration)
{
    if (!music_update_scheduled)
    {
        return;
    }
    music_update_at += duration;
}

void process_scheduled_music_update()
{
    if (!music_update_scheduled)
    {
        return;
    }
    if (music_update_at > Clock::now())
    {
        return;
    }
    cancel_scheduled_music_update();
    apply_volume_drop_modifier(false);
}
// end scheduled music update functions
//=============================================================================

// add/remove the volume drop to the audio channels while speech is playing
void apply_volume_drop_modifier(bool apply_modifier)
{
    Game &game = Game::Current();
    for (int i = NUM_SPEECH_CHANS; i < game.GameChannelCount; i++)
    {
        auto *playback = AudioChans::GetChannelIfPlaying(i);
        if (playback && playback->sourceClipID >= 0)
        {
            if (apply_modifier)
                apply_volume_drop_to_clip(playback);
            else
                playback->apply_volume_modifier(0); // reset modifier
        }
    }
}

// Checks if speech voice-over is currently playing, and reapply volume drop to all other active clips
void update_volume_drop_if_voiceover()
{
    apply_volume_drop_modifier(Game::Current().Play.HasSpeechVoice);
}

// Sync logical game channels with the audio backend:
// startup new assigned clips, apply changed parameters.
void sync_audio_playback()
{
    for (int i = 0; i < TOTAL_AUDIO_CHANNELS; ++i)
    { // update the playing channels, and dispose the finished / invalid ones
        auto *playback = AudioChans::GetChannelIfPlaying(i);
        if (playback && !playback->update())
        {
            AudioChans::DeleteClipOnChannel(i);
        }
    }
}

// Update the music, and advance the crossfade on a step
// (this should only be called once per game loop)
void update_audio_system_on_game_loop()
{
    update_polled_stuff();

    // Sync logical game channels with the audio backend
    // NOTE: we update twice, first time here - because we need to know
    // which clips are still playing before updating the sound transitions
    // and queues, then second time later - because we need to apply any
    // changes to channels / parameters.
    // TODO: investigate options for optimizing this.
    sync_audio_playback();

    process_scheduled_music_update();

    audio_update_polled_stuff();

    if (get_loop_counter() % 5 == 0) // TODO: investigate why we do this each 5 frames?
    {
        update_directional_sound_vol();
    }

    // Sync logical game channels with the audio backend again
    sync_audio_playback();
}

int IsMusicVoxAvailable()
{
    return EngineServices::Current().SeparateMusicLib ? 1 : 0;
}
