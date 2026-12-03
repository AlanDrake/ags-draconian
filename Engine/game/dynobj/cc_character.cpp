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
#include "game/dynobj/cc_character.h"

#include "game/character_def.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_init.h"
#include "game/world/character.h"
#include "script/cc_common.h" // cc_error
#include "script/cc_common.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;

const char *CCCharacter::GetType()
{
    return "Character";
}

size_t CCCharacter::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t);
}

void CCCharacter::Serialize(const void *address, Stream *out)
{
    const Character *ch = static_cast<const Character *>(address);
    out->WriteInt32(ch->ID);
}

void CCCharacter::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    Game &game = Game::Current();
    int char_id = in->ReadInt32();
    RegisterRestoredStaticObject(index, game.Characters, game.Handles.Characters, char_id, this);
}

uint8_t CCCharacter::ReadInt8(const void *address, intptr_t offset)
{
    // The only variable of the old script struct still readable is 'on' (CHF_ENABLED); C3, script ABI
    const Character *ch = static_cast<const Character *>(address);
    const int on_offset = 28 * sizeof(int32_t) /* first var group */
                          + 301 * sizeof(int16_t) /* inventory */ + sizeof(int16_t) * 2 /* two shorts */ +
                          40 /* name */ + 20 /* scrname */;
    if (offset == on_offset)
        return (ch->Flags & CHF_ENABLED) != 0;
    cc_error("ScriptCharacter: unsupported 'char' variable offset %" PRIdPTR, offset);
    return 0;
}

void CCCharacter::WriteInt8(void *address, intptr_t offset, uint8_t val)
{
    // The only variable of the old script struct still writable is 'on' (CHF_ENABLED); C3, script ABI
    Character *ch = static_cast<Character *>(address);
    const int on_offset = 28 * sizeof(int32_t) /* first var group */
                          + 301 * sizeof(int16_t) /* inventory */ + sizeof(int16_t) * 2 /* two shorts */ +
                          40 /* name */ + 20 /* scrname */;
    if (offset == on_offset)
        ch->Flags = (ch->Flags & ~CHF_ENABLED) | ((CHF_ENABLED | CHF_VISIBLE) * val);
    else
        cc_error("ScriptCharacter: unsupported 'char' variable offset %" PRIdPTR, offset);
}

int16_t CCCharacter::ReadInt16(const void *address, intptr_t offset)
{
    cc_error("ScriptCharacter: unsupported 'short' variable offset %" PRIdPTR, offset);
    return 0;
}

void CCCharacter::WriteInt16(void *address, intptr_t offset, int16_t val)
{
    cc_error("ScriptCharacter: unsupported 'short' variable offset %" PRIdPTR, offset);
}

int32_t CCCharacter::ReadInt32(const void *address, intptr_t offset)
{
    cc_error("ScriptCharacter: unsupported 'int' variable offset %" PRIdPTR, offset);
    return 0;
}

void CCCharacter::WriteInt32(void *address, intptr_t offset, int32_t val)
{
    cc_error("ScriptCharacter: unsupported 'int' variable offset %" PRIdPTR, offset);
}
