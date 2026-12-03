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
#include "script/dynobj/managed_object_pool.h"

#include <algorithm>
#include <cassert>
#include <cinttypes>
#include <cstring>
#include <utility>
#include <vector>

#include "debug/out.h"
#include "script/cc_common.h"
#include "util/bbop.h"
#include "util/memorystream.h"
#include "util/stream.h"
#include "util/string_utils.h" // fputstring, etc

using namespace AGS;
using namespace AGS::Common;

const auto OBJECT_CACHE_MAGIC_NUMBER = 0xa30b;
const auto OBJECT_CACHE_SAVE_VERSION = 2;
const auto SERIALIZE_BUFFER_SIZE = 10240;
const auto GARBAGE_COLLECTION_INTERVAL = 1024; // in times objects added
const auto PRINT_STATS_INTERVAL = 1023;        // bitmask!, in times ran GC
const auto RESERVED_SIZE = 2048;

int ManagedObjectPool::Remove(ManagedObject &o, bool force)
{
    if (!o.isUsed())
    {
        return 1;
    } // already removed
    stats.Removed++;
    stats.RemovedPersistent += ((o.gcRefCount & ManagedObject::GC_FLAG_EXCLUDED) != 0);
    o.refCount = 0;                     // mark as disposing, to avoid any access
    o.callback->Dispose(o.addr, force); // we always dispose and remove now!
    handleByAddress.erase(o.addr);
    ManagedObjectLog("Line %d Disposed managed object handle=%d", currentline, o.handle);
    objects.Free(o.handle);
    return 1;
}

int32_t ManagedObjectPool::AddRef(int32_t handle)
{
    if (handle < 1 || (size_t)handle >= objects.size())
    {
        return 0;
    }
    auto &o = objects[handle];
    if (!o.isUsed())
    {
        return 0;
    }
    o.refCount++;
    ManagedObjectLog("Line %d AddRef: handle=%d new refcount=%d", currentline, o.handle, o.refCount);
    return o.refCount;
}

int ManagedObjectPool::CheckDispose(int32_t handle)
{
    if (handle < 1 || (size_t)handle >= objects.size())
    {
        return 1;
    }
    auto &o = objects[handle];
    if (!o.isUsed())
    {
        return 1;
    }
    if (o.refCount >= 1)
    {
        return 0;
    }
    gcUsedList.erase(o.gcItUsed);
    return Remove(o);
}

int32_t ManagedObjectPool::SubRefCheckDispose(int32_t handle)
{
    if (handle < 1 || (size_t)handle >= objects.size())
    {
        return 0;
    }
    auto &o = objects[handle];
    if (!o.isUsed())
    {
        return 0;
    }
    if (o.refCount <= 0)
    {
        assert(false);
        return 0;
    } // already disposed / disposing

    o.refCount--;
    const auto new_ref_count = o.refCount;
    const auto can_be_disposed =
        ((o.gcRefCount & ManagedObject::GC_FLAG_EXCLUDED) == 0) && (o.addr != disableDisposeForObject);
    if (can_be_disposed && o.refCount <= 0)
    {
        gcUsedList.erase(o.gcItUsed);
        Remove(o);
    }
    // object could be removed at this point, don't use any values.
    ManagedObjectLog("Line %d SubRef: handle=%d new refcount=%d canBeDisposed=%d", currentline, handle, new_ref_count,
                     can_be_disposed);
    return new_ref_count;
}

int32_t ManagedObjectPool::SubRefNoCheck(int32_t handle)
{
    if (handle < 1 || (size_t)handle >= objects.size())
    {
        return 0;
    }
    auto &o = objects[handle];
    if (!o.isUsed())
    {
        return 0;
    }
    if (o.refCount <= 0)
    {
        return 0;
    } // already disposed / disposing
    o.refCount--;
    ManagedObjectLog("Line %d SubRefNoCheck: handle=%d new refcount=%d", currentline, handle, o.refCount);
    return o.refCount;
}

int32_t ManagedObjectPool::AddressToHandle(void *addr)
{
    if (addr == nullptr)
    {
        return 0;
    }
    auto it = handleByAddress.find(addr);
    if (it == handleByAddress.end())
    {
        return 0;
    }
    return it->second;
}

// this function is called often (whenever a pointer is used)
void *ManagedObjectPool::HandleToAddress(int32_t handle)
{
    if (handle < 1 || (size_t)handle >= objects.size())
    {
        return nullptr;
    }
    auto &o = objects[handle];
    if (!o.isUsed())
    {
        return nullptr;
    }
    return o.addr;
}

IScriptObject *ManagedObjectPool::AddressToManager(void *addr)
{
    if (addr == nullptr)
    {
        return nullptr;
    }
    auto it = handleByAddress.find(addr);
    if (it == handleByAddress.end())
    {
        return nullptr;
    }
    auto &o = objects[it->second];
    return o.callback;
}

// this function is called often (whenever a pointer is used)
ScriptValueType ManagedObjectPool::HandleToAddressAndManager(int32_t handle, void *&object, IScriptObject *&manager)
{
    if ((handle < 1 || (size_t)handle >= objects.size()) || !objects[handle].isUsed())
    {
        object = nullptr;
        manager = nullptr;
        return kScValUndefined;
    }
    const auto &o = objects[handle];
    object = o.addr;
    manager = o.callback;
    return o.obj_type;
}

void ManagedObjectPool::RunGarbageCollectionIfAppropriate()
{
    if (objectCreationCounter <= GARBAGE_COLLECTION_INTERVAL)
        return;

    RunGarbageCollection();
    if ((stats.GCTimesRun & PRINT_STATS_INTERVAL) == 0)
        PrintStats();
    objectCreationCounter = 0;
}

void ManagedObjectPool::RunGarbageCollection()
{
    stats.GCTimesRun++;
    //
    // Proper GC resolving detached objects and circular dependencies
    //
    // TODO: search for a way to optimize "persistent object check" inside
    // the TraverseRefs callbacks: these 'if' checks may potentially slow
    // things down in case of a very big number of objects.
    //
    // Step 0: remove objects that have 0 refs already
    // Step 1: copy current ref counts
    for (auto it = gcUsedList.begin(); it != gcUsedList.end();)
    {
        assert(it->handle > 0);
        auto test_it = it++;
        auto &obj = objects[test_it->handle];
        assert((obj.gcRefCount & ManagedObject::GC_FLAG_EXCLUDED) == 0); // not persistent
        assert(obj.refCount >= 0);                                       // just to make certain it's not underflow
        if (obj.refCount == 0)
        {
            gcUsedList.erase(test_it);
            Remove(obj);
            stats.RemovedGC++;
        }
        else
        {
            obj.gcRefCount = obj.refCount;
        }
    }
    // Step 2: remove all internal references: that is references
    // which are stored in objects themselves
    for (auto &gco : gcUsedList)
    {
        auto &objs = objects;
        auto &obj = objects[gco.handle];
        assert(obj.handle > 0 && obj.refCount >= 0); // valid and refcount did not underflow
        objects[gco.handle].callback->TraverseRefs(
            obj.addr,
            [&objs](int handle)
            {
                if ((handle != 0) &&
                    ((objs[handle].gcRefCount & ManagedObject::GC_FLAG_EXCLUDED) == 0)) // not persistent
                    objs[handle].gcRefCount--;
            });
    }
    // Step 3: move all gc objects with 0 remaining counter to the removal list
    for (auto it = gcUsedList.begin(); it != gcUsedList.end();)
    {
        if (objects[it->handle].gcRefCount == 0)
        {
            auto move_it = it++;
            gcRemList.splice(gcRemList.end(), gcUsedList, move_it);
        }
        else
        {
            ++it;
        }
    }
    // Step 4: add internal references for all objects remaining
    // in the normal list
    for (auto &gco : gcUsedList)
    {
        auto &objs = objects;
        objects[gco.handle].callback->TraverseRefs(
            objects[gco.handle].addr,
            [&objs](int handle)
            {
                if ((handle != 0) &&
                    ((objs[handle].gcRefCount & ManagedObject::GC_FLAG_EXCLUDED) == 0)) // not persistent
                    objs[handle].gcRefCount++;
            });
    }
    // Step 5: move all gc objects with > 0 counter back from the removal list
    // FIXME: is there way to optimize this?
    int times_moved = 0;
    do
    {
        auto &objs = objects;
        times_moved = 0;
        for (auto it = gcRemList.begin(); it != gcRemList.end();)
        {
            auto test_it = it++;
            if (objects[test_it->handle].gcRefCount > 0)
            {
                gcUsedList.splice(gcUsedList.end(), gcRemList, test_it);
                objects[test_it->handle].gcItUsed = test_it; // ugh... scary
                objects[test_it->handle].callback->TraverseRefs(
                    objects[test_it->handle].addr,
                    [&objs](int handle)
                    {
                        if ((handle != 0) &&
                            ((objs[handle].gcRefCount & ManagedObject::GC_FLAG_EXCLUDED) == 0)) // not persistent
                            objs[handle].gcRefCount++;
                    });
                times_moved = 1;
            }
        }
    } while (times_moved > 0);
    // Step 6: dispose those remaining in the removal list
    stats.RemovedGC += gcRemList.size();
    stats.RemovedGCDetached += gcRemList.size();
    for (auto it = gcRemList.begin(); it != gcRemList.end();)
    {
        auto rem_it = it++;
        Remove(objects[rem_it->handle]);
        gcRemList.erase(rem_it);
    }
    assert(gcRemList.empty());
    ManagedObjectLog("Ran garbage collection");
}

int ManagedObjectPool::Add(int handle, void *address, IScriptObject *callback, ScriptValueType obj_type,
                           bool persistent)
{
    auto &o = objects[handle];
    assert(!o.isUsed());

    o = ManagedObject(obj_type, handle, address, callback);

    handleByAddress.insert({address, o.handle});
    if (persistent)
    { // mark persistent object as excluded from GC
        o.gcRefCount = ManagedObject::GC_FLAG_EXCLUDED;
        stats.AddedPersistent++;
    }
    else
    { // if regular - then add to the GC scan
        o.gcItUsed = gcUsedList.insert(gcUsedList.end(), GCObject(o.handle));
        objectCreationCounter++;
    }
    stats.Added++;
    stats.MaxObjectsPresent = std::max(stats.MaxObjectsPresent, stats.Added - stats.Removed);
    ManagedObjectLog("Allocated managed object type=%s, handle=%d, addr=%08X", callback->GetType(), handle, address);
    return o.handle;
}

int ManagedObjectPool::AddObject(void *address, IScriptObject *callback, ScriptValueType obj_type, bool persistent)
{
    if (!address)
    {
        cc_error("Attempt to assign null pointer as a managed object");
        return 0;
    }
    int32_t handle = objects.Add();
    return Add(handle, address, callback, obj_type, persistent);
}

int ManagedObjectPool::AddUnserializedObject(void *address, IScriptObject *callback, int handle,
                                             ScriptValueType obj_type, bool persistent)
{
    if (!address)
    {
        cc_error("Attempt to assign null pointer as a managed object");
        return 0;
    }
    if (handle < 1)
    {
        cc_error("Attempt to assign invalid handle: %d", handle);
        return 0;
    }
    objects.Set(handle);
    return Add(handle, address, callback, obj_type, persistent);
}

void ManagedObjectPool::WriteToDisk(Stream *out)
{
    // Use this opportunity to clean up any non-referenced pointers
    RunGarbageCollection();
    WriteImpl(out);
}

void ManagedObjectPool::WriteImpl(Common::Stream *out) const
{
    std::vector<uint8_t> serialize_buffer;
    serialize_buffer.resize(SERIALIZE_BUFFER_SIZE);

    out->WriteInt32(OBJECT_CACHE_MAGIC_NUMBER);
    out->WriteInt32(OBJECT_CACHE_SAVE_VERSION);

    int size = 0;
    for (size_t i = 1; i < objects.size(); i++)
    {
        auto const &o = objects[i];
        if (o.isUsed())
            size++;
    }
    out->WriteInt32(size);

    for (const auto &o : objects)
    {
        if (!o.isUsed())
        {
            continue;
        }

        // handle
        out->WriteInt32(o.handle);
        // write the type of the object
        StrUtil::WriteCStr(o.callback->GetType(), out);
        // now write the object data
        int bytes_written = o.callback->Serialize(o.addr, serialize_buffer.data(), serialize_buffer.size());
        if ((bytes_written < 0) && ((size_t)(-bytes_written) > serialize_buffer.size()))
        {
            // buffer not big enough, re-allocate with requested size
            serialize_buffer.resize(-bytes_written);
            bytes_written = o.callback->Serialize(o.addr, serialize_buffer.data(), serialize_buffer.size());
        }
        assert(bytes_written >= 0);
        out->WriteInt32(bytes_written);
        out->Write(serialize_buffer.data(), bytes_written);
        out->WriteInt32(o.refCount);

        ManagedObjectLog("Wrote handle = %d", o.handle);
    }
}

// The largest handle that a restore takes (the user's choice, PLAN.md 5.13): the pool's table is as long as the
// highest handle, and a freed handle is taken again, so the highest one is about the most objects alive at a time; a
// damaged save's handle made a table of gigabytes. The table of this many handles takes about 200 MB.
static const int32_t kMaxRestoredHandle = 1 << 22;

int ManagedObjectPool::ReadFromDisk(Stream *in, ICCObjectCollectionReader *reader)
{
    if (in->ReadInt32() != OBJECT_CACHE_MAGIC_NUMBER)
    {
        cc_error("Invalid data format");
        return -1;
    }

    auto version = in->ReadInt32();
    if (version < OBJECT_CACHE_SAVE_VERSION || version > OBJECT_CACHE_SAVE_VERSION)
    {
        cc_error("Data version %d is not supported", version);
        return -1;
    }

    char type_name_buffer[200];
    std::vector<char> serialize_buffer;
    serialize_buffer.resize(SERIALIZE_BUFFER_SIZE);

    int object_count = in->ReadInt32();
    for (int i = 0; i < object_count; i++)
    {
        auto handle = in->ReadInt32();
        StrUtil::ReadCStr(type_name_buffer, in, sizeof(type_name_buffer));
        const int32_t saved_size = in->ReadInt32();
        if (saved_size < 0)
        {
            cc_error("Invalid object entry (#%d, handle %d): a size of %d", i, handle, saved_size);
            return -1;
        }
        const size_t num_bytes = static_cast<size_t>(saved_size);
        // read a megabyte at a time, the buffer growing as the bytes arrive: a size that the stream does not back (a
        // damaged save's: up to 2 GB) made a buffer of that size before the entry was refused as incomplete
        const size_t max_piece = 1u << 20;
        size_t read_bytes = 0;
        while (read_bytes < num_bytes)
        {
            const size_t piece = std::min(num_bytes - read_bytes, max_piece);
            if (serialize_buffer.size() < read_bytes + piece)
                serialize_buffer.resize(read_bytes + piece);
            const size_t got = in->Read(serialize_buffer.data() + read_bytes, piece);
            read_bytes += got;
            if (got < piece)
                break;
        }
        // the entry ends with its reference count, read before the entry is given to the reader: a stream that ends
        // before it was cut short (a truncated save), and the reader is never given a partial entry
        int32_t ref_count_le = 0;
        const size_t read_count = in->Read(&ref_count_le, sizeof(ref_count_le));
        if ((handle < 1) || (handle > kMaxRestoredHandle) || (type_name_buffer[0] == 0) || (read_bytes != num_bytes) ||
            (read_count != sizeof(ref_count_le)))
        {
            cc_error("Invalid or incomplete object entry (#%d, handle %d)", i, handle);
            return -1;
        }
        const int ref_count = BBOp::Int32FromLE(ref_count_le);
        // Delegate work to ICCObjectReader; it gives its reason to cc_error
        if (!reader->Unserialize(handle, type_name_buffer, serialize_buffer.data(), saved_size))
            return -1;
        if (objects.IndexExists(handle))
        {
            objects[handle].refCount = ref_count;
            ManagedObjectLog("Read object handle = %d, ref count %d", handle, objects[handle].refCount);
        }
        else
        {
            ManagedObjectLog("Failed to unserialize object at handle %d", handle);
        }
    }

    return 0;
}

void ManagedObjectPool::Reset()
{
    for (auto &o : objects)
    {
        if (!o.isUsed())
        {
            continue;
        }
        Remove(o, true);
    }
    objects.Clear();
    gcUsedList.clear();
    gcRemList.clear();

    PrintStats();
}

void ManagedObjectPool::PrintStats()
{
    Debug::Printf(kDbgGroup_ManObj, kDbgMsg_Info,
                  "Managed Pool stats:\n"
                  "\tObjects present:             %10" PRIu64 "\n"
                  "\tPersistent objects:          %10" PRIu64 "\n"
                  "\tMax objects present at once: %10" PRIu64 "\n"
                  "\tTotal objects added:         %10" PRIu64 "\n"
                  "\tPersistent objects added:    %10" PRIu64 "\n"
                  "\tTotal objects removed:       %10" PRIu64 "\n"
                  "\tPersistent objects removed:  %10" PRIu64 "\n"
                  "\tObjects removed by GC:       %10" PRIu64 "\n"
                  "\tDetached removed by GC:      %10" PRIu64 "\n"
                  "\tTimes GC ran:                %10" PRIu64 "",
                  stats.Added - stats.Removed, stats.AddedPersistent - stats.RemovedPersistent, stats.MaxObjectsPresent,
                  stats.Added, stats.AddedPersistent, stats.Removed, stats.RemovedPersistent, stats.RemovedGC,
                  stats.RemovedGCDetached, stats.GCTimesRun);
}

void ManagedObjectPool::TraverseManagedObjects(const String &type, PfnProcessObject proc)
{
    for (const auto &o : objects)
    {
        if (!o.isUsed() || type != o.callback->GetType())
            continue;
        proc(o.handle, o.callback);
    }
}

ManagedObjectPool::ManagedObjectPool() : objects(1), objectCreationCounter(0)
{
    objects.Reserve(RESERVED_SIZE);
    handleByAddress.reserve(RESERVED_SIZE);
}

void ManagedObjectPool::RemapTypeids(const std::unordered_map<uint32_t, uint32_t> &typeid_map)
{
    for (const auto &o : objects)
    {
        if (!o.isUsed())
            continue;
        o.callback->RemapTypeids(o.addr, typeid_map);
    }
}

void ManagedObjectPool::Swap(ManagedObjectPool &other) noexcept
{
    // the objects keep iterators into gcUsedList: std::list::swap keeps them valid, now in the list swapped with them
    objects.Swap(other.objects);
    handleByAddress.swap(other.handleByAddress);
    gcUsedList.swap(other.gcUsedList);
    gcRemList.swap(other.gcRemList);
    std::swap(objectCreationCounter, other.objectCreationCounter);
    std::swap(stats, other.stats);
    std::swap(disableDisposeForObject, other.disableDisposeForObject);
}

bool ManagedObjectPool::RebindAddress(void *from, void *to)
{
    const auto it = handleByAddress.find(from);
    if (it == handleByAddress.end())
        return false;
    assert(handleByAddress.find(to) == handleByAddress.end());
    const int32_t handle = it->second;
    handleByAddress.erase(it);
    handleByAddress.insert({to, handle});
    objects[handle].addr = to;
    return true;
}

bool ManagedObjectPool::HasObjectInRange(const void *begin, const void *end) const
{
    const auto first = reinterpret_cast<uintptr_t>(begin);
    const auto last = reinterpret_cast<uintptr_t>(end);
    for (const auto &entry : handleByAddress)
    {
        const auto address = reinterpret_cast<uintptr_t>(entry.first);
        if (address >= first && address < last)
            return true;
    }
    return false;
}


ManagedObjectPool pool;
