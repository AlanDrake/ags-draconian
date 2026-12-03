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
#include "game/dynobj/script_string.h"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "game/lib/string.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"
#include "util/utf8.h"

using namespace AGS::Common;

ScriptString myScriptStringImpl;

const char *ScriptString::GetType()
{
    return "String";
}

int ScriptString::Dispose(void *address, bool /*force*/)
{
    delete[] (static_cast<uint8_t *>(address) - MemHeaderSz);
    return 1;
}

size_t ScriptString::CalcSerializeSize(const void *address)
{
    const Header &hdr = GetHeader(address);
    return hdr.Length + 1 + FileHeaderSz;
}

void ScriptString::Serialize(const void *address, Stream *out)
{
    const Header &hdr = GetHeader(address);
    out->WriteInt32(hdr.Length);
    out->Write(address, hdr.Length + 1); // the saved text includes the terminating 0
}

void ScriptString::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    size_t len = in->ReadInt32();
    uint8_t *buf = new uint8_t[len + 1 + MemHeaderSz];
    char *text_ptr = reinterpret_cast<char *>(buf + MemHeaderSz);
    in->Read(text_ptr, len + 1); // the saved text includes the terminating 0
    text_ptr[len] = 0;           // in case the save held another byte there
    Header &hdr = reinterpret_cast<Header &>(*buf);
    hdr.Length = len;
    hdr.ULength = static_cast<uint32_t>(Utf8::CharCountLenient(text_ptr));
    hdr.LastCharIdx = 0u;
    hdr.LastCharOff = 0u;
    ccRegisterUnserializedObject(index, text_ptr, this);
}

DynObjectRef ScriptString::CreateObject(uint8_t *buf)
{
    char *text_ptr = reinterpret_cast<char *>(buf + MemHeaderSz);
    int32_t handle = ccRegisterManagedObject(text_ptr, &myScriptStringImpl);
    if (handle == 0)
    {
        delete[] buf;
        return DynObjectRef();
    }
    return DynObjectRef(handle, text_ptr, &myScriptStringImpl);
}

ScriptString::Buffer ScriptString::CreateBuffer(size_t len, size_t ulen)
{
    assert(ulen <= len);
    std::unique_ptr<uint8_t[]> buf(new uint8_t[len + 1 + MemHeaderSz]);
    auto *header = reinterpret_cast<Header *>(buf.get());
    header->Length = len;
    header->ULength = ulen;
    header->LastCharIdx = 0;
    header->LastCharOff = 0;
    return Buffer(std::move(buf), len + 1 + MemHeaderSz);
}

DynObjectRef ScriptString::Create(const char *text)
{
    if (!text)
        return DynObjectRef();

    size_t len;
    const size_t ulen = Utf8::CharCountLenient(text, len);
    auto buf = CreateBuffer(len, ulen);
    memcpy(buf.Get(), text, len + 1);
    return CreateObject(buf._buf.release());
}

DynObjectRef ScriptString::Create(Buffer &&strbuf)
{
    uint8_t *buf = strbuf._buf.release();
    auto *header = reinterpret_cast<Header *>(buf);
    char *text_ptr = reinterpret_cast<char *>(buf + MemHeaderSz);
    text_ptr[header->Length] = 0; // fixup in case buffer did not have one added
    if ((header->Length > 0) && (header->ULength == 0u))
    {
        // NOTE: we use this as an opportunity to recalc Length too, as this
        // costs us no extra time, but lets fixup in case there's a '0' in the middle
        size_t len;
        const size_t ulen = Utf8::CharCountLenient(text_ptr, len);
        header->Length = static_cast<uint32_t>(len);
        header->ULength = static_cast<uint32_t>(ulen);
    }
    return CreateObject(buf);
}
