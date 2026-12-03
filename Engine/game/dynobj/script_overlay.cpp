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
#include "game/dynobj/script_overlay.h"

#include "debug/debug_log.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/runtime_defines.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/common.h"
#include "util/stream.h"

using namespace AGS::Common;

const char *ScriptOverlay::GetType()
{
    return "Overlay";
}

int ScriptOverlay::Dispose(void * /*address*/, bool force)
{
    // The managed object is being deleted: the overlay must not dispose it again later
    if (_overlayID >= 0)
    {
        auto *overlay = get_overlay(_overlayID);
        if (overlay)
        {
            overlay->DetachScriptObject();
        }
    }

    // Removed voluntarily (the script's pointer went out of scope): remove the overlay too.
    // A forced disposal (a restored save, for one) keeps it.
    if ((!force) && (Overlay_GetValid(this)))
    {
        Remove();
    }

    delete this;
    return 1;
}

size_t ScriptOverlay::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t);
}

void ScriptOverlay::Serialize(const void * /*address*/, Stream *out)
{
    out->WriteInt32(_overlayID);
}

void ScriptOverlay::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    _overlayID = in->ReadInt32();
    // NOTE: some older formats had 3 more int32 here, which we exclude now
    ccRegisterUnserializedObject(index, this, this);
}

void ScriptOverlay::Remove()
{
    if (_overlayID < 0)
    {
        debug_script_warn("Overlay.Remove: overlay is invalid, could have been removed earlier.");
        return;
    }
    remove_screen_overlay(_overlayID);
    _overlayID = -1;
}

const char *ScriptAnimatedOverlay::GetType()
{
    return "AnimatedOverlay";
}

int ScriptAnimatedOverlay::Dispose(void *address, bool force)
{
    if (!force && _overlayID >= 0)
    {
        RemoveAnimatedOverlay(_overlayID);
    }

    return ScriptOverlay::Dispose(address, force);
}
