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
// Dynamic object management utilities.
// TODO: frankly, many of these functions could be factored out by a direct
// use of ManagedPool class.
//
//=============================================================================
#pragma once

#include <cstddef>
#include <iterator>
#include <vector>

#include "script/dynobj/cc_script_object.h"
#include "script/runtimescriptvalue.h"
#include "util/string.h"

// Forward declaration
namespace AGS
{
namespace Common
{
class Stream;
}
} // namespace AGS

// register a memory handle for the object and allow script pointers to point to it
int32_t ccRegisterManagedObject(void *object, IScriptObject *, ScriptValueType obj_type = kScValScriptObject);
// register a new object and add a reference count
int32_t ccRegisterManagedObjectAndRef(void *object, IScriptObject *callback,
                                      ScriptValueType obj_type = kScValScriptObject);
// register a new object and mark it persistent (always referenced by the engine)
int32_t ccRegisterPersistentObject(void *object, IScriptObject *callback,
                                   ScriptValueType obj_type = kScValScriptObject);
// register a de-serialized object
int32_t ccRegisterUnserializedObject(int handle, void *object, IScriptObject *,
                                     ScriptValueType obj_type = kScValScriptObject);
// register a de-serialized object and mark it persistent (always referenced by the engine)
int32_t ccRegisterUnserializedPersistentObject(int handle, void *object, IScriptObject *callback,
                                               ScriptValueType obj_type = kScValScriptObject);
// register a de-serialized static object, which a save names by its index in the game's list: the element `index` of
// `objects`, its handle kept in `handles[index]`. An index outside either list (an object that the game no longer has:
// a component that the save left out, a longer list that the restore allowed) registers nothing, so that the script's
// pointers to it read as null.
template <typename TList>
void RegisterRestoredStaticObject(int handle, TList &objects, std::vector<int> &handles, int index,
                                  IScriptObject *callback)
{
    if (index < 0 || static_cast<size_t>(index) >= std::size(objects) || static_cast<size_t>(index) >= handles.size())
        return;
    handles[index] = ccRegisterUnserializedPersistentObject(handle, &objects[index], callback);
}
// register the object, unless it's already registered; returns its handle
int32_t ccRegisterPersistentObjectIfMissing(void *object, IScriptObject *);
// remove all registered objects
void ccUnregisterAllObjects();
// serialize all objects to disk
void ccSerializeAllObjects(AGS::Common::Stream *out);
// un-serialise all objects (will remove all currently registered ones)
int ccUnserializeAllObjects(AGS::Common::Stream *in, ICCObjectCollectionReader *callback);
// dispose the object if RefCount==0
void ccAttemptDisposeObject(int32_t handle);
// translate between object handles and memory addresses
int32_t ccGetObjectHandleFromAddress(void *address);
void *ccGetObjectAddressFromHandle(int32_t handle);
IScriptObject *ccGetObjectManager(void *address);
ScriptValueType ccGetObjectAddressAndManagerFromHandle(int32_t handle, void *&object, IScriptObject *&manager);

int ccAddObjectReference(int32_t handle);
int ccReleaseObjectReference(int32_t handle);

// Helper functions for assigning managed object handles.
// TODO: implement a RAII kind of a wrapper over managed handle that uses these automatically.

// Retrieves object's handle, adds reference count and returns a handle.
int ccAssignObjectHandle(void *address);
// Decrements handle's reference count, returns 0 (easy to use as assigment).
int ccRemoveObjectHandle(int handle);
// Replaces one handle with another using same rules as a smart pointer:
// tests handles for equality, decrements old handle's reference count,
// increments new handle's reference count. Returns new handle.
int ccReplaceObjectHandle(int32_t old_handle, int32_t new_handle);
// Replaces one handle with another (got from real address) using same rules as a smart pointer:
// tests handles for equality, decrements old handle's reference count,
// increments new handle's reference count. Returns new handle.
int ccReplaceObjectHandle(int32_t old_handle, void *new_address);

typedef std::function<void(int handle, IScriptObject *obj)> PfnProcessManagedObject;
// Iterates all managed objects identified by their Type ID, and runs a callback for each of them
void ccTraverseManagedObjects(const AGS::Common::String &type, PfnProcessManagedObject proc);
