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

#include <memory>

#include "game/navigation/route_finder.h"
#include "script/dynobj/cc_ags_dynamic_object.h"


class ScriptPathfinder : public AGSCCDynamicObject
{
public:
    virtual AGS::Engine::IRouteFinder *GetRouteFinder() = 0;
    virtual void SyncPathfinder() = 0;
};

class ScriptMaskPathfinder : public ScriptPathfinder
{
public:
    // Creates and registers a MaskPathfinder
    static ScriptMaskPathfinder *CreateFromMaskSprite(int mask_sprite);
    // An object for Unserialize, which registers it
    ScriptMaskPathfinder() = default;

    AGS::Engine::IRouteFinder *GetRouteFinder() override;
    void SyncPathfinder() override;

    void SetMaskSprite(int mask_sprite);

    const char *GetType() override;
    int Dispose(void *address, bool force) override;
    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;

private:
    size_t CalcSerializeSize(const void *address) override;
    void Serialize(const void *address, AGS::Common::Stream *out) override;

    uint32_t _maskSprite = 0u;
    std::unique_ptr<AGS::Engine::MaskRouteFinder> _finder;
};

// The current room's walkable areas without the blocking rectangles of the solid characters and objects
// (prepare_walkable_areas): every one of them for Room.PathFinder; for Character.PathFinder, the ones that
// character's own walks avoid
class RoomPathfinder : public ScriptPathfinder
{
public:
    // Creates and registers a RoomPathfinder; source_char is the character it finds the way for, -1 none
    static RoomPathfinder *Create(int source_char = -1);
    // An object for Unserialize, which registers it
    RoomPathfinder() = default;

    AGS::Engine::IRouteFinder *GetRouteFinder() override;
    void SyncPathfinder() override;

    const char *GetType() override;
    int Dispose(void *address, bool force) override;
    // A source character outside the game's list (a damaged save) becomes none
    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;

private:
    size_t CalcSerializeSize(const void *address) override;
    void Serialize(const void *address, AGS::Common::Stream *out) override;

    AGS::Engine::MaskRouteFinder *_finder = nullptr;
    int32_t _sourceChar = -1;
};
