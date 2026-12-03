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
#include "game/video/video.h"

#ifndef AGS_NO_VIDEO_PLAYER
#include <cassert>
#include <cinttypes>

#include "data/assetmanager.h"
#include "debug/debug_log.h"
#include "device/sys_events.h"
#include "game/audio/audio.h"
#include "game/dynobj/script_video_player.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_loop_state.h"
#include "game/game_state.h"
#include "game/input/joystick.h"
#include "game/render/draw.h"
#include "game/render/dynamic_sprite.h"
#include "gfx/graphics_driver.h"
#include "gfx/sprite_cache.h"
#include "main/game_run.h"
#include "media/video/video_core.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/memory_compat.h"
#include "util/path.h"

using namespace AGS::Common;
using namespace AGS::Engine;


static bool video_check_user_input(VideoSkipType skip);

//-----------------------------------------------------------------------------
// BlockingVideoPlayer game state
//-----------------------------------------------------------------------------
namespace AGS
{
namespace Engine
{

// Blocking video playback state
class BlockingVideoPlayer : public GameLoopState
{
public:
    BlockingVideoPlayer(int player_id, int video_flags, int state_flags, VideoSkipType skip);
    ~BlockingVideoPlayer() override;

    PlaybackState GetPlayState() const { return _playbackState; }

    void Begin() override;
    void End() override;
    void Draw() override;
    bool Run() override;

    void Pause() override;
    void Resume() override;

private:
    void StopVideo();
    void PrintStats();

    int _playerID = 0;
    String _assetName; // for diagnostics
    int _videoFlags = 0;
    int _stateFlags = 0;
    bool _isSoftwareRender = false;
    // Stores frame bitmap received from the VideoPlayer,
    // for software renderer, because it has to be locked in DDB
    std::unique_ptr<Bitmap> _recvBitmap;
    IDriverDependantBitmap *_videoDDB = nullptr;
    Rect _dstRect;
    float _oldFps = 0.f;
    VideoSkipType _skip = VideoSkipNone;
    PlaybackState _playbackState = PlayStateInvalid;

    // Statistics
    struct Statistics
    {
        struct ProcStat
        {
            float MaxTime = 0.f;
            float AvgTime = 0.f;
            uint64_t TotalTime = 0u;
            uint64_t Count = 0u;
        };

        ProcStat PrepareFrame; // time spent on preparing a frame for display
        ProcStat DisplayFrame; // time spent on rendering a frame
    } _stats;
    bool _statsReady = false;
};

BlockingVideoPlayer::BlockingVideoPlayer(int player_id, int video_flags, int state_flags, VideoSkipType skip)
    : _playerID(player_id),
      _videoFlags(video_flags),
      _stateFlags(state_flags),
      _skip(skip)
{
    assert(_playerID >= 0);
    auto player = video_core_get_player(_playerID);
    if (player)
        _assetName = player->GetName();
}

BlockingVideoPlayer::~BlockingVideoPlayer()
{
    StopVideo();
}

void BlockingVideoPlayer::Begin()
{
    EngineServices &services = EngineServices::Current();
    assert(_playerID >= 0);
    assert(services.GfxDriver);

    // Optionally stop the game audio
    if ((_stateFlags & kVideoState_StopGameAudio) != 0)
    {
        stop_all_sound_and_music();
    }

    // Clear the screen before starting playback
    // TODO: for hardware-accelerated drivers, whilst playing FLIC,
    // we might require to make a screenshot of the last screen,
    // in order to draw first partial FLIC frames onto that.
    if ((_stateFlags & kVideoState_ClearScreen) != 0)
    {
        if (services.GfxDriver->UsesMemoryBackBuffer())
        {
            services.GfxDriver->GetMemoryBackBuffer()->Clear();
        }
    }

    auto player = video_core_get_player(_playerID);

    // Optionally adjust game speed, but only if it's lower than video's FPS
    auto video_fps = player->GetFramerate();
    auto game_fps = get_game_speed();
    _oldFps = game_fps;
    if (((_stateFlags & kVideoState_SetGameFps) != 0) && (game_fps < video_fps))
    {
        set_game_speed(video_fps);
    }

    // Setup video
    if ((_videoFlags & kVideo_EnableVideo) != 0)
    {
        _isSoftwareRender = !services.GfxDriver->HasAcceleratedTransform();
        Size frame_sz = player->GetFrameSize();
        Rect dest = PlaceInRect(Game::Current().Viewports.GetMainViewport(), RectWH(frame_sz),
                                ((_stateFlags & kVideoState_Stretch) == 0) ? kPlaceCenter : kPlaceStretchProportional);
        // override the stretch option if necessary
        if (frame_sz == dest.GetSize())
            _stateFlags &= ~kVideoState_Stretch;
        else
            _stateFlags |= kVideoState_Stretch;

        // We only need to resize target bitmap for software renderer,
        // because texture-based ones can scale the texture themselves.
        if (_isSoftwareRender && (frame_sz != dest.GetSize()))
        {
            player->SetTargetFrame(dest.GetSize());
        }

        const int dst_depth = player->GetTargetDepth();
        if (!_isSoftwareRender || ((_stateFlags & kVideoState_Stretch) == 0))
        {
            _videoDDB = services.GfxDriver->CreateDDB(frame_sz.Width, frame_sz.Height, dst_depth, kTxFlags_Opaque);
        }
        else
        {
            _videoDDB = services.GfxDriver->CreateDDB(dest.GetWidth(), dest.GetHeight(), dst_depth, kTxFlags_Opaque);
        }
        _dstRect = dest;
    }

    // Poll player once in order to buffer at least one video frame
    player->Poll();

    // Start the playback
    player->Play();
    _playbackState = player->GetPlayState();
    _statsReady = true;
}

void BlockingVideoPlayer::End()
{
    EngineServices &services = EngineServices::Current();
    StopVideo();

    set_game_speed(_oldFps);

    // Clear the screen after stopping playback
    if ((_stateFlags & kVideoState_ClearScreen) != 0)
    {
        if (services.GfxDriver->UsesMemoryBackBuffer())
        {
            services.GfxDriver->GetMemoryBackBuffer()->Clear();
        }
    }

    invalidate_screen();
    // drop any input which they might have done while it was playing
    ags_clear_input_queue();

    // Restore the game audio if we stopped them before the video playback
    if ((_stateFlags & kVideoState_StopGameAudio) != 0)
    {
        // TODO: the sound restoration here was based on legacy AmbientSound system
        // need to reimplement using modern one? need to investigate how it worked before
    }
}

void BlockingVideoPlayer::Pause()
{
    assert(_playerID >= 0);
    auto player = video_core_get_player(_playerID);
    player->Pause();
}

void BlockingVideoPlayer::Resume()
{
    assert(_playerID >= 0);
    auto player = video_core_get_player(_playerID);
    player->Play();
}

bool BlockingVideoPlayer::Run()
{
    assert(_playerID >= 0);
    if (_playerID < 0)
        return false;
    // Loop until finished or skipped by player
    if (IsPlaybackDone(GetPlayState()))
        return false;

    sys_evt_process_pending();
    // Check user input skipping the video
    if (video_check_user_input(_skip))
        return false;

    // Update/render next frame
    std::unique_ptr<Bitmap> frame;
    {
        auto player = video_core_get_player(_playerID);
        _playbackState = player->GetPlayState();
        if ((_videoFlags & kVideo_EnableVideo) != 0)
            frame = player->GetReadyFrame();
    }

    if ((_videoFlags & kVideo_EnableVideo) != 0)
    {
        if (frame)
        {
            const auto start_tp = Clock::now();
            EngineServices::Current().GfxDriver->UpdateDDBFromBitmap(_videoDDB, frame.get());
            _videoDDB->SetStretch(_dstRect.GetWidth(), _dstRect.GetHeight(), false);
            const auto end_tp = Clock::now();

            if (_isSoftwareRender)
            {
                // In software mode we have to lock the frame bitmap until the next frame
                // pops out, because it's used in rendering directly.
                if (_recvBitmap)
                {
                    auto player = video_core_get_player(_playerID);
                    player->ReleaseFrame(std::move(_recvBitmap));
                }
                _recvBitmap = std::move(frame);
            }
            else
            {
                auto player = video_core_get_player(_playerID);
                player->ReleaseFrame(std::move(frame));
            }

            // Stats
            const float dur_ms = ToMillisecondsF(end_tp - start_tp);
            _stats.PrepareFrame.Count++;
            _stats.PrepareFrame.TotalTime += static_cast<uint64_t>(dur_ms);
            _stats.PrepareFrame.MaxTime = std::max(_stats.PrepareFrame.MaxTime, dur_ms);
            _stats.PrepareFrame.AvgTime =
                static_cast<double>(_stats.PrepareFrame.TotalTime) / _stats.PrepareFrame.Count;
        }
    }

    Draw();

    // update the game and wait for next frame
    UpdateGameAudioOnly();
    return IsPlaybackReady(GetPlayState());
}

void BlockingVideoPlayer::Draw()
{
    EngineServices &services = EngineServices::Current();
    const auto start_tp = Clock::now();
    if (_videoDDB && _videoDDB->IsValid())
    {
        services.GfxDriver->BeginSpriteBatch(Game::Current().Viewports.GetMainViewport(), SpriteTransform());
        services.GfxDriver->DrawSprite(_dstRect.Left, _dstRect.Top, _videoDDB);
        services.GfxDriver->EndSpriteBatch();
    }
    render_to_screen();

    // Stats
    const auto end_tp = Clock::now();
    const float dur_ms = ToMillisecondsF(end_tp - start_tp);
    _stats.DisplayFrame.Count++;
    _stats.DisplayFrame.TotalTime += static_cast<uint64_t>(dur_ms);
    _stats.DisplayFrame.MaxTime = std::max(_stats.DisplayFrame.MaxTime, dur_ms);
    _stats.DisplayFrame.AvgTime = static_cast<double>(_stats.DisplayFrame.TotalTime) / _stats.DisplayFrame.Count;
}

void BlockingVideoPlayer::StopVideo()
{
    // Stop player and wait for the thread to stop
    if (_playerID >= 0)
    {
        video_core_slot_stop(_playerID);
        _playerID = -1;
    }

    if (_videoDDB)
        EngineServices::Current().GfxDriver->DestroyDDB(_videoDDB);
    _videoDDB = nullptr;

    PrintStats();
    _statsReady = false;
}

void BlockingVideoPlayer::PrintStats()
{
    if (!_statsReady)
        return;

    Debug::Printf("BlockingVideoPlayer stats: \"%s\""
                  "\n\ttotal frames on input: %" PRIu64 "\n\tmax time per preparing a video frame: %.2f ms"
                  "\n\tavg time per preparing a video frame: %.2f ms"
                  "\n\ttotal time on preparing video frames: %" PRIu64 " ms"
                  "\n\ttotal render passes (depends on game fps): %" PRIu64 "\n\tmax time per render: %.2f ms"
                  "\n\tavg time per render: %.2f ms"
                  "\n\ttotal time on render: %" PRIu64 " ms",
                  _assetName.GetCStr(), _stats.PrepareFrame.Count, _stats.PrepareFrame.MaxTime,
                  _stats.PrepareFrame.AvgTime, _stats.PrepareFrame.TotalTime, _stats.DisplayFrame.Count,
                  _stats.DisplayFrame.MaxTime, _stats.DisplayFrame.AvgTime, _stats.DisplayFrame.TotalTime);
}

std::unique_ptr<BlockingVideoPlayer> gl_Video;

} // namespace Engine
} // namespace AGS


//-----------------------------------------------------------------------------
// Legacy Blocking video API
//-----------------------------------------------------------------------------
// Running the single video playback
//-----------------------------------------------------------------------------
// Checks input events, tells if the video should be skipped
static bool video_check_user_input(VideoSkipType skip)
{
    for (InputType type = kInputNone; ags_hasinputevent_ready(type);)
    {
        if (type == kInputKeyboard)
        {
            KeyInput key_input;
            if (run_service_key_controls(key_input) && !IsAGSServiceKey(key_input.Key))
            {
                if ((key_input.Key == eAGSKeyCodeEscape) && (skip == VideoSkipEscape))
                    return true; // skip on Escape key
                if (skip >= VideoSkipAnyKey)
                    return true; // skip on any key
            }
        }
        else if (type == kInputMouse)
        {
            eAGSMouseButton mouse_button;
            if (run_service_mb_controls(mouse_button) && (skip == VideoSkipKeyOrMouse))
                return true; // skip on mouse click
        }
        else if (type == kInputGamepad)
        {
            GamepadInput gamepad_input;
            if (run_service_gamepad_controls(gamepad_input) && (skip == VideoSkipAnyKey) &&
                is_default_gamepad_skip_button_pressed(gamepad_input.Button))
                return true; // skip on ABXY
        }
    }
    return false;
}

static HError video_single_run(const String &asset_name, int video_flags, int state_flags, VideoSkipType skip)
{
    auto video_stream = EngineServices::Current().Assets->OpenAsset(asset_name);
    if (!video_stream)
    {
        return new Error("Failed to open file: %s", asset_name.GetCStr());
    }

    VideoInitParams params;
    params.Flags = static_cast<VideoFlags>(video_flags);
    params.TargetColorDepth = Game::Current().Def().GetColorDepth();

    video_core_init();
    auto slot = video_core_slot_init(std::move(video_stream), asset_name, Path::GetFileExtension(asset_name), params);
    if (slot < 0)
    {
        return new Error(String::FromFormat("Failed to run video: %s", asset_name.GetCStr()));
    }

    gl_Video.reset(new BlockingVideoPlayer(slot, video_flags, state_flags, skip));
    gl_Video->Begin();
    while (gl_Video->Run())
        ;
    gl_Video->End();
    gl_Video = {};

    return HError::None();
}

HError play_flc_video(int flic_number, int video_flags, int state_flags, VideoSkipType skip)
{
    EngineServices &services = EngineServices::Current();
    // Try couple of various filename formats
    String flic_name = String::FromFormat("flic%d.flc", flic_number);
    if (!services.Assets->DoesAssetExist(flic_name))
    {
        flic_name.Format("flic%d.fli", flic_number);
        if (!services.Assets->DoesAssetExist(flic_name))
            return new Error("FLIC animation flic%d.flc nor flic%d.fli were found", flic_number, flic_number);
    }

    return video_single_run(flic_name, video_flags, state_flags, skip);
}

HError play_theora_video(const String &name, int video_flags, int state_flags, VideoSkipType skip)
{
    return video_single_run(name, video_flags, state_flags, skip);
}

void video_single_pause()
{
    if (gl_Video)
        gl_Video->Pause();
}

void video_single_resume()
{
    if (gl_Video)
        gl_Video->Resume();
}

void video_single_stop()
{
    gl_Video = {};
}

//-----------------------------------------------------------------------------
// Non-blocking video API
//-----------------------------------------------------------------------------

VideoControl::VideoControl(int video_id, int sprite_id) : _videoID(video_id), _spriteID(sprite_id)
{
    auto player = video_core_get_player(video_id);
    _frameRes = player->GetFrameSize();
    _frameRate = player->GetFramerate();
    _durMs = player->GetDurationMs();
    _frameCount = _durMs * 1000.0 / _frameRate;
}

VideoControl::~VideoControl()
{
    if (_scriptHandle >= 0)
    {
        ScriptVideoPlayer *sc_video = (ScriptVideoPlayer *)ccGetObjectAddressFromHandle(_scriptHandle);
        if (sc_video)
        {
            sc_video->Invalidate();
            // FIXME: need to fix ManagedPool to avoid recursive Dispose of disposing object!!
            //ccAttemptDisposeObject(_scriptHandle);
        }
    }
}

void VideoControl::SetScriptHandle(int sc_handle)
{
    _scriptHandle = sc_handle;
    // TODO: do we need to check & invalidate previous handle, if there was any?
}

bool VideoControl::Play()
{
    if (!IsReady())
        return false;
    _state = PlaybackState::PlayStatePlaying;
    return true;
}

void VideoControl::Pause()
{
    if (!IsReady())
        return;
    auto player = video_core_get_player(_videoID);
    player->Pause();
    _state = player->GetPlayState();
}

bool VideoControl::NextFrame()
{
    if (!IsReady())
        return false;

    std::unique_ptr<Bitmap> new_frame;
    // Lock video player, sync play state and retrieve a new frame
    {
        auto player = video_core_get_player(_videoID);
        player->Pause();
        _state = player->GetPlayState();
        _posMs = player->GetPositionMs();
        _frameIndex = player->GetFrameIndex();
        new_frame = player->NextFrame();
    }

    if (!new_frame)
        return false;

    // Apply a new frame, return old frame to the player
    auto old_frame = SetNewFrame(std::move(new_frame));
    if (old_frame)
    {
        auto player = video_core_get_player(_videoID);
        player->ReleaseFrame(std::move(old_frame));
    }
    return true;
}

uint32_t VideoControl::SeekFrame(uint32_t frame)
{
    if (!IsReady())
        return -1;
    auto player = video_core_get_player(_videoID);
    player->Pause();
    uint32_t new_pos = player->SeekFrame(frame);
    _state = player->GetPlayState();
    _posMs = player->GetPositionMs();
    _frameIndex = player->GetFrameIndex();
    return new_pos;
}

float VideoControl::SeekMs(float pos_ms)
{
    if (!IsReady())
        return -1.f;
    auto player = video_core_get_player(_videoID);
    player->Pause();
    float new_pos = player->Seek(pos_ms);
    _state = player->GetPlayState();
    _posMs = player->GetPositionMs();
    _frameIndex = player->GetFrameIndex();
    return new_pos;
}

std::unique_ptr<Bitmap> VideoControl::SetNewFrame(std::unique_ptr<Bitmap> new_frame)
{
    EngineServices &services = EngineServices::Current();
    // FIXME: this is ugly to use different levels of sprite interface here,
    // expand dynamic_sprite group of functions instead!
    auto old_sprite = services.Sprites.RemoveSprite(_spriteID);
    services.Sprites.SetSprite(_spriteID, std::move(new_frame), SPF_DYNAMICALLOC | SPF_OBJECTOWNED);
    game_sprite_updated(_spriteID, false);
    return old_sprite;
}

bool VideoControl::Update()
{
    if (!IsReady())
        return false;

    std::unique_ptr<Bitmap> new_frame;
    // Lock video player, sync play state and retrieve a new frame
    {
        auto player = video_core_get_player(_videoID);
        // Get current video state
        PlaybackState core_state = player->GetPlayState();
        _posMs = player->GetPositionMs();
        _frameIndex = player->GetFrameIndex();

        // If video playback already stopped on its own, then exit update early
        if (IsPlaybackDone(core_state))
        {
            _state = core_state;
            return false;
        }

        // Apply new parameters, do this early in case we start playback
        if (_paramsChanged)
        {
            auto vol_f = static_cast<float>(_volume) / 255.0f;
            if (vol_f < 0.0f)
            {
                vol_f = 0.0f;
            }
            if (vol_f > 1.0f)
            {
                vol_f = 1.0f;
            }

            auto speed_f = _speed;
            if (speed_f <= 0.0)
            {
                speed_f = 1.0f;
            }

            player->SetVolume(vol_f);
            player->SetSpeed(speed_f);
            player->SetLooping(_looping);
            _paramsChanged = false;
        }

        // Apply new playback state
        if (_state != core_state)
        {
            switch (_state)
            {
            case PlaybackState::PlayStatePlaying:
                player->Play();
                _state = player->GetPlayState();
                break;
            default: /* do nothing */ break;
            }
        }

        if (_state != PlaybackState::PlayStatePlaying)
            return false;

        // Try get new video frame
        new_frame = player->GetReadyFrame();
    }

    // Apply a new frame, return old frame to the player
    if (new_frame)
    {
        auto old_frame = SetNewFrame(std::move(new_frame));
        if (old_frame)
        {
            auto player = video_core_get_player(_videoID);
            player->ReleaseFrame(std::move(old_frame));
        }
    }
    return true;
}


HError open_video(const char *name, int video_flags, int &video_id)
{
    Game &game = Game::Current();
    std::unique_ptr<Stream> video_stream(EngineServices::Current().Assets->OpenAsset(name));
    if (!video_stream)
        return new Error(String::FromFormat("Failed to open file: %s", name));

    if (game.Videos.Controls.empty())
        video_core_init(); // start the thread

    VideoInitParams params;
    params.Flags = static_cast<VideoFlags>(video_flags);
    params.TargetColorDepth = game.Def().GetColorDepth();
    int video_slot = video_core_slot_init(std::move(video_stream), name, Path::GetFileExtension(name), params);
    if (video_slot < 0) // FIXME: return errors from slot_init?
        return new Error(String::FromFormat("Failed to initialize video player for %s", name));

    // Allocate a sprite slot for this video player's frames;
    // note that the very first frame could be a dummy frame created as a placeholder
    std::unique_ptr<Bitmap> first_frame;
    {
        auto player = video_core_get_player(video_slot);
        first_frame = player->GetEmptyFrame();
    }
    int sprite_slot = add_dynamic_sprite(std::move(first_frame));
    if (sprite_slot <= 0)
        return new Error("No free sprite slot to render video to");

    auto video_ctrl = std::make_unique<VideoControl>(video_slot, sprite_slot);
    game.Videos.Controls[video_slot] = std::move(video_ctrl);

    // NOTE: we do not start playback right away,
    // but do so during the synchronization step (see sync_video_playback).

    video_id = video_slot;
    return HError::None();
}

VideoControl *get_video_control(int video_id)
{
    auto &controls = Game::Current().Videos.Controls;
    auto it = controls.find(video_id);
    if (it == controls.end())
        return nullptr;
    return it->second.get();
}

void video_stop(int video_id)
{
    auto &controls = Game::Current().Videos.Controls;
    auto it = controls.find(video_id);
    if (it == controls.end())
        return; // wrong index

    int video_slot = it->first;
    video_core_slot_stop(video_slot);
    free_dynamic_sprite(it->second->GetSpriteID());
    controls.erase(video_slot);

    if (controls.empty())
        video_core_shutdown(); // stop the thread to avoid redundant processing
}

void sync_video_playback()
{
    Game &game = Game::Current();
    for (auto &obj : game.Videos.Controls)
    {
        VideoControl *video_ctrl = obj.second.get();
        video_ctrl->Update();
    }
}

void update_video_system_on_game_loop()
{
    sync_video_playback();
}

//-----------------------------------------------------------------------------

void video_shutdown()
{
    video_single_stop();
    video_core_shutdown();
    Game::Current().Videos.Controls.clear();
}

void PauseGameVideos(Game &game)
{
    for (const auto &entry : game.Videos.Controls)
    {
        if (entry.second->GetState() == PlaybackState::PlayStatePlaying)
        {
            auto player = video_core_get_player(entry.first);
            player->Pause();
        }
    }
}

bool StopGameVideos(Game &game)
{
    assert(&Game::Current() == &game);
    auto &controls = game.Videos.Controls;
    const bool had_videos = !controls.empty();
    for (const auto &entry : controls)
        video_core_slot_stop(entry.first);
    controls.clear();
    return had_videos;
}

void StopIdleVideoCore()
{
    if (Game::Current().Videos.Controls.empty())
        video_core_shutdown();
}

#else // AGS_NO_VIDEO_PLAYER

//-----------------------------------------------------------------------------
// Stubs for the video support
//-----------------------------------------------------------------------------

using namespace AGS::Common;

HError play_theora_video(const AGS::Common::String &name, int, int, AGS::Engine::VideoSkipType)
{
    return new Error("Video playback is not supported in this engine build.");
}
HError play_flc_video(int, int, int, AGS::Engine::VideoSkipType)
{
    return new Error("Video playback is not supported in this engine build.");
}
void video_single_pause() {}
void video_single_resume() {}
void video_single_stop() {}

HError open_video(const char *, int, int &)
{
    return new Error("Video playback is not supported in this engine build.");
}
VideoControl *get_video_control(int)
{
    return nullptr;
}
void video_stop(int) {}
void sync_video_playback() {}
void update_video_system_on_game_loop() {}
void video_shutdown() {}
void PauseGameVideos(Game &) {}
bool StopGameVideos(Game &)
{
    return false;
}
void StopIdleVideoCore() {}

// Game::Videos holds VideoControl objects (none in this build), so the class needs its destructor
VideoControl::~VideoControl() = default;
void VideoControl::SetScriptHandle(int) {}
bool VideoControl::Play()
{
    return false;
}
void VideoControl::Pause() {}
bool VideoControl::NextFrame()
{
    return false;
}
uint32_t VideoControl::SeekFrame(uint32_t)
{
    return -1;
}
float VideoControl::SeekMs(float)
{
    return -1.f;
}

#endif // AGS_NO_VIDEO_PLAYER
