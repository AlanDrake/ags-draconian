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
#include "media/audio/sound.h"

#include <list>
#include <unordered_map>

#include "data/assetmanager.h"
#include "debug/out.h"
#include "game/audio_clip_def.h"
#include "game/game.h"
#include "media/audio/audio_core.h"
#include "media/audio/audiodefines.h"
#include "platform/base/engine_services.h"
#include "util/path.h"
#include "util/resourcecache.h"
#include "util/stream.h"
#include "util/string_compat.h"
#include "util/string_types.h"

using namespace AGS::Common;
using namespace AGS::Engine;

// Sound cache, stores most recent used sounds, tracks use history with MRU list.
class SoundCache final : public ResourceCache<String, std::shared_ptr<std::vector<uint8_t>>>
{
public:
    typedef std::shared_ptr<std::vector<uint8_t>> DataRef;

    SoundCache() : ResourceCache(DEFAULT_SOUNDCACHESIZE_KB) {}

private:
    // Calculates item size; expects to return 0 if an item is invalid
    // and should not be added to the cache.
    size_t CalcSize(const DataRef &item) override
    {
        assert(item);
        return item ? item->size() : 0u;
    }
};


// Maximal sound asset size which is allowed to be loaded at once;
// anything larger will be streamed
static size_t MaxLoadAtOnce = DEFAULT_SOUNDLOADATONCE_KB;
static SoundCache SndCache;

void soundcache_set_rules(size_t max_load_at_once, size_t max_cache_size)
{
    MaxLoadAtOnce = max_load_at_once;
    SndCache.SetMaxCacheSize(max_cache_size);
    Debug::Printf("Sound cache set: %zu KB", max_cache_size / 1024);
}

void soundcache_clear()
{
    SndCache.Clear();
}

void soundcache_precache(const AssetPath &asset_path)
{
    if (SndCache.GetMaxCacheSize() == 0)
        return; // cache is disabled
    if (SndCache.Exists(asset_path.Name))
        return; // already in cache
    auto s_in = EngineServices::Current().Assets->OpenAsset(asset_path);
    if (!s_in)
        return; // failed to open asset
    size_t asset_size = static_cast<size_t>(s_in->GetLength());
    if (asset_size > MaxLoadAtOnce)
        return; // too big for the cache
    // Read and put into the cache
    auto sound_data = std::make_shared<std::vector<uint8_t>>(asset_size);
    s_in->Read(sound_data->data(), asset_size);
    SndCache.Put(asset_path.Name, sound_data);
}

std::unique_ptr<SoundClip> load_sound_clip(const AssetPath &asset_path, const char *extension_hint, bool loop)
{
    size_t asset_size;
    std::unique_ptr<Stream> s_in;
    auto sound_data = SndCache.Get(asset_path.Name);
    if (sound_data)
    {
        asset_size = sound_data->size();
    }
    else
    {
        s_in = EngineServices::Current().Assets->OpenAsset(asset_path);
        if (!s_in)
            return nullptr;
        asset_size = static_cast<size_t>(s_in->GetLength());
    }

    const auto asset_ext = AGS::Common::Path::GetFileExtension(asset_path.Name);
    const auto ext_hint = asset_ext.IsEmpty() ? String(extension_hint) : asset_ext;

    int slot{};
    // If sound data was cached, or asset's size is small enough to load at once,
    // then load/use it and update the cache if necessary
    if (sound_data || asset_size <= MaxLoadAtOnce)
    {
        if (!sound_data)
        {
            sound_data.reset(new std::vector<uint8_t>(asset_size));
            s_in->Read(sound_data->data(), asset_size);
            SndCache.Put(asset_path.Name, sound_data);
        }
        slot = audio_core_slot_init(sound_data, ext_hint, loop);
    }
    // Otherwise, if asset's size is too large, start streaming
    else
    {
        slot = audio_core_slot_init(std::move(s_in), ext_hint, loop);
    }

    if (slot < 0)
    {
        return nullptr;
    }

    const auto sound_type = AudioClipDef::GetAudioFileTypeFromExt(ext_hint.GetCStr());
    return std::unique_ptr<SoundClip>(new SoundClip(slot, sound_type, loop));
}
