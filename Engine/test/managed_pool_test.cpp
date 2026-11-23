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
// The managed object pool behind script pointers: an object gets a handle,
// lives while it has references and is disposed when the last one goes; an
// array of pointers releases what it points to (and leaves the disposal to the
// pool); handle 0 is null, and an unknown handle or address is an error rather
// than a crash; two pools exchange their objects (Swap), and a static object
// takes another address (RebindAddress). A saved pool is input: an entry that no
// reader knows refuses the read, and a static object that the save names outside
// the game's lists registers nothing. Collecting reference cycles needs typed
// objects from compiled scripts and is not tested here.
//
//=============================================================================
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/audio/audio_clip.h"
#include "game/dynobj/all_dynamic_classes.h"
#include "game/dynobj/script_objects.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/world/character.h"
#include "gtest/gtest.h"
#include "gui/guibutton.h"
#include "script/cc_common.h"
#include "script/cc_reflect.h"
#include "script/dynobj/cc_ags_dynamic_object.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/managed_object_pool.h"
#include "script/dynobj/script_user_object.h"
#include "util/memory.h"
#include "util/memorystream.h"
#include "util/stream.h"

using namespace AGS::Common;

// Fixture for the managed object pool. The engine globals it touches:
// - pool: objects are added and released by each test; anything a test leaves is removed in TearDown
// - the script error state (cc_get_error), cleared before and after each test
class ManagedPool : public ::testing::Test
{
protected:
    void SetUp() override { cc_clear_error(); }

    void TearDown() override
    {
        pool.Reset();
        cc_clear_error();
    }

    DynObjectRef NewObject(size_t size = 8) { return ScriptUserObject::Create(AGS::RTTI::NoType, size); }
};

TEST_F(ManagedPool, ObjectHasAHandleAndAnAddress)
{
    const DynObjectRef ref = NewObject();
    ASSERT_GT(ref.Handle(), 0);
    ASSERT_NE(nullptr, ref.Obj());
    EXPECT_EQ(ref.Obj(), pool.HandleToAddress(ref.Handle()));
    EXPECT_EQ(ref.Handle(), pool.AddressToHandle(ref.Obj()));
    EXPECT_EQ(ref.Mgr(), pool.AddressToManager(ref.Obj()));
    void *obj = nullptr;
    IScriptObject *mgr = nullptr;
    EXPECT_EQ(kScValScriptObject, pool.HandleToAddressAndManager(ref.Handle(), obj, mgr));
    EXPECT_EQ(ref.Obj(), obj);
    EXPECT_EQ(ref.Mgr(), mgr);
    // two objects never share a handle
    const DynObjectRef other = NewObject();
    EXPECT_NE(ref.Handle(), other.Handle());
}

TEST_F(ManagedPool, LastReleaseDisposesTheObject)
{
    const DynObjectRef ref = NewObject();
    EXPECT_EQ(1, ccAddObjectReference(ref.Handle()));
    EXPECT_EQ(2, ccAddObjectReference(ref.Handle()));
    ccReleaseObjectReference(ref.Handle());
    EXPECT_EQ(ref.Obj(), pool.HandleToAddress(ref.Handle()));
    ccReleaseObjectReference(ref.Handle());
    EXPECT_EQ(nullptr, pool.HandleToAddress(ref.Handle()));
    EXPECT_EQ(0, pool.AddressToHandle(ref.Obj()));
}

TEST_F(ManagedPool, ObjectBeingReturnedIsNotDisposed)
{
    // a function returning a new object releases its local reference before the caller takes one
    const DynObjectRef ref = NewObject();
    ccAddObjectReference(ref.Handle());
    pool.disableDisposeForObject = ref.Obj();
    ccReleaseObjectReference(ref.Handle());
    pool.disableDisposeForObject = nullptr;
    EXPECT_EQ(ref.Obj(), pool.HandleToAddress(ref.Handle()));
}

TEST_F(ManagedPool, HandleZeroIsNull)
{
    EXPECT_EQ(nullptr, ccGetObjectAddressFromHandle(0));
    EXPECT_EQ(0, ccGetObjectHandleFromAddress(nullptr));
    void *obj = this;
    IScriptObject *mgr = nullptr;
    EXPECT_EQ(kScValUndefined, ccGetObjectAddressAndManagerFromHandle(0, obj, mgr));
    EXPECT_EQ(nullptr, obj);
    EXPECT_FALSE(cc_has_error());
    EXPECT_EQ(0, ccAddObjectReference(0));
    EXPECT_EQ(0, ccReleaseObjectReference(0));
}

TEST_F(ManagedPool, UnknownHandleIsAnError)
{
    void *obj = nullptr;
    IScriptObject *mgr = nullptr;
    EXPECT_EQ(kScValUndefined, ccGetObjectAddressAndManagerFromHandle(987654, obj, mgr));
    ASSERT_TRUE(cc_has_error());
    EXPECT_NE(std::string::npos, std::string(cc_get_error().ErrorString.GetCStr()).find("invalid handle 987654"));
    EXPECT_EQ(nullptr, pool.HandleToAddress(987654));
    EXPECT_EQ(nullptr, pool.HandleToAddress(-5));
}

TEST_F(ManagedPool, AddressOutsideThePoolIsAnError)
{
    int local = 0;
    EXPECT_EQ(-1, ccGetObjectHandleFromAddress(&local));
    ASSERT_TRUE(cc_has_error());
    EXPECT_NE(std::string::npos,
              std::string(cc_get_error().ErrorString.GetCStr()).find("not in the managed object pool"));
}

TEST_F(ManagedPool, ArrayOfPointersReleasesItsElements)
{
    // int-sized slots that hold object handles, as script arrays of pointers do
    const DynObjectRef array = CCDynamicArray::CreateOld(2, sizeof(int32_t), true);
    ASSERT_GT(array.Handle(), 0);
    const DynObjectRef first = NewObject();
    const DynObjectRef second = NewObject();
    auto *slots = static_cast<uint8_t *>(array.Obj());
    Memory::WriteInt32LE(slots, first.Handle());
    Memory::WriteInt32LE(slots + sizeof(int32_t), second.Handle());
    ccAddObjectReference(first.Handle());
    ccAddObjectReference(second.Handle());
    EXPECT_EQ(2u, CCDynamicArray::GetHeader(array.Obj()).ElemCount);

    ccAddObjectReference(array.Handle());
    ccReleaseObjectReference(array.Handle());
    EXPECT_EQ(nullptr, pool.HandleToAddress(array.Handle()));
    // the elements lose the array's references, but the array does not dispose them:
    // that is left to the pool's next check (or garbage collection)
    EXPECT_EQ(first.Obj(), pool.HandleToAddress(first.Handle()));
    pool.CheckDispose(first.Handle());
    pool.CheckDispose(second.Handle());
    EXPECT_EQ(nullptr, pool.HandleToAddress(first.Handle()));
    EXPECT_EQ(nullptr, pool.HandleToAddress(second.Handle()));
}

TEST_F(ManagedPool, ElementWithAnotherReferenceOutlivesTheArray)
{
    const DynObjectRef array = CCDynamicArray::CreateOld(1, sizeof(int32_t), true);
    const DynObjectRef kept = NewObject();
    Memory::WriteInt32LE(array.Obj(), kept.Handle());
    ccAddObjectReference(kept.Handle()); // the array's
    ccAddObjectReference(kept.Handle()); // somebody else's

    ccAddObjectReference(array.Handle());
    ccReleaseObjectReference(array.Handle());
    EXPECT_EQ(nullptr, pool.HandleToAddress(array.Handle()));
    EXPECT_EQ(kept.Obj(), pool.HandleToAddress(kept.Handle()));
    ccReleaseObjectReference(kept.Handle());
    EXPECT_EQ(nullptr, pool.HandleToAddress(kept.Handle()));
}

TEST_F(ManagedPool, ArrayHeaderHasCountAndSize)
{
    const DynObjectRef array = CCDynamicArray::CreateOld(5, 12, false);
    const auto &hdr = CCDynamicArray::GetHeader(array.Obj());
    EXPECT_EQ(5u, hdr.ElemCount);
    EXPECT_EQ(60u, hdr.TotalSize);
}

TEST_F(ManagedPool, RestoredStructKeepsItsDataAndTheSharedManager)
{
    const DynObjectRef ref = NewObject(2 * sizeof(int32_t));
    ref.Mgr()->WriteInt32(ref.Obj(), 0, 17);
    ref.Mgr()->WriteInt32(ref.Obj(), sizeof(int32_t), 29);
    ccAddObjectReference(ref.Handle());
    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        ccSerializeAllObjects(&out);
    }
    ccUnregisterAllObjects();
    ASSERT_EQ(nullptr, pool.HandleToAddress(ref.Handle()));

    AGSDeSerializer reader;
    Stream in(std::make_unique<VectorStream>(saved));
    ASSERT_EQ(0, ccUnserializeAllObjects(&in, &reader));
    void *restored = pool.HandleToAddress(ref.Handle());
    ASSERT_NE(nullptr, restored);
    // the manager of all structs is one global object, not one allocated for each restored struct
    EXPECT_EQ(&globalDynamicStruct, pool.AddressToManager(restored));
    EXPECT_EQ(17, globalDynamicStruct.ReadInt32(restored, 0));
    EXPECT_EQ(29, globalDynamicStruct.ReadInt32(restored, sizeof(int32_t)));
}

// A script object type that no reader knows: a plugin's type whose plugin is not loaded
struct UnknownTypeManager final : AGSCCDynamicObject
{
    static constexpr const char *kTypeName = "NoSuchType";
    const char *GetType() override { return kTypeName; }
    void Unserialize(int /*index*/, Stream * /*in*/, size_t /*data_sz*/) override {}

private:
    size_t CalcSerializeSize(const void * /*address*/) override { return sizeof(int32_t); }
    void Serialize(const void * /*address*/, Stream *out) override { out->WriteInt32(7); }
};

// The pool as a save holds it, with one object registered under the given manager; the pool is emptied after
std::vector<uint8_t> SavedPoolOf(void *object, IScriptObject *manager)
{
    const int32_t handle = ccRegisterPersistentObject(object, manager);
    EXPECT_GT(handle, 0);
    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        ccSerializeAllObjects(&out);
    }
    ccUnregisterAllObjects();
    return saved;
}

// A saved object of a type that no reader knows refuses the pool's read with the type's name, where it ended the engine
// (a save is read into a game aside: the running game goes on)
TEST_F(ManagedPool, UnknownObjectTypeRefusesTheRead)
{
    UnknownTypeManager manager;
    int32_t object = 0;
    const std::vector<uint8_t> saved = SavedPoolOf(&object, &manager);
    AGSDeSerializer reader;
    Stream in(std::make_unique<VectorStream>(saved));
    EXPECT_EQ(-1, ccUnserializeAllObjects(&in, &reader));
    ASSERT_TRUE(cc_has_error());
    EXPECT_NE(std::string::npos,
              std::string(cc_get_error().ErrorString.GetCStr()).find("unknown object type 'NoSuchType'"))
        << cc_get_error().ErrorString.GetCStr();
}

// A negative size of an entry refuses the read, where it became a size_t near SIZE_MAX that the buffer was resized to
TEST_F(ManagedPool, NegativeEntrySizeRefusesTheRead)
{
    UnknownTypeManager manager;
    int32_t object = 0;
    std::vector<uint8_t> saved = SavedPoolOf(&object, &manager);
    // the pool's header (magic number, version, count: three int32), the entry's handle, its type's name with the
    // terminating zero, then the entry's size
    const size_t size_at = 4 * sizeof(int32_t) + std::strlen(UnknownTypeManager::kTypeName) + 1;
    ASSERT_LT(size_at + sizeof(int32_t), saved.size());
    ASSERT_EQ(static_cast<int32_t>(sizeof(int32_t)), Memory::ReadInt32LE(saved.data() + size_at));
    Memory::WriteInt32LE(saved.data() + size_at, -5);
    AGSDeSerializer reader;
    Stream in(std::make_unique<VectorStream>(saved));
    EXPECT_EQ(-1, ccUnserializeAllObjects(&in, &reader));
    ASSERT_TRUE(cc_has_error());
    EXPECT_NE(std::string::npos, std::string(cc_get_error().ErrorString.GetCStr()).find("a size of -5"))
        << cc_get_error().ErrorString.GetCStr();
}

// A handle past the largest that a restore takes (2^22) refuses the read, where the pool's table was made as long as
// the handle: gigabytes for a damaged save's (found by the save reader's fuzz target, PLAN.md 5.13); the largest passes
TEST_F(ManagedPool, HandlePastTheLargestRefusesTheRead)
{
    for (const int32_t handle : {(1 << 22) + 1, INT32_MAX, 1 << 22})
    {
        SCOPED_TRACE(handle);
        UnknownTypeManager manager;
        int32_t object = 0;
        std::vector<uint8_t> saved = SavedPoolOf(&object, &manager);
        // the pool's header (magic number, version, count: three int32), then the entry's handle
        const size_t handle_at = 3 * sizeof(int32_t);
        ASSERT_LT(handle_at + sizeof(int32_t), saved.size());
        Memory::WriteInt32LE(saved.data() + handle_at, handle);
        cc_clear_error();
        AGSDeSerializer reader;
        Stream in(std::make_unique<VectorStream>(saved));
        const int result = ccUnserializeAllObjects(&in, &reader);
        if (handle > (1 << 22))
        {
            EXPECT_EQ(-1, result);
            ASSERT_TRUE(cc_has_error());
            EXPECT_NE(std::string::npos, std::string(cc_get_error().ErrorString.GetCStr())
                                             .find(String::FromFormat("handle %d", handle).GetCStr()))
                << cc_get_error().ErrorString.GetCStr();
        }
        else
        {
            // the reader refuses it for its type, which no manager reads (UnknownTypeManager): not for its handle
            EXPECT_EQ(std::string::npos, std::string(cc_get_error().ErrorString.GetCStr()).find("handle"))
                << cc_get_error().ErrorString.GetCStr();
        }
    }
}

// The restored pool of one static object that the save names by an index (its `id`, `ID` or GUI and control indexes),
// read into the running game: the handle that the object had in the save
int32_t RestoreStaticObject(void *object, IScriptObject *manager)
{
    const int32_t handle = ccRegisterPersistentObject(object, manager);
    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        ccSerializeAllObjects(&out);
    }
    ccUnregisterAllObjects();
    AGSDeSerializer reader;
    Stream in(std::make_unique<VectorStream>(saved));
    EXPECT_EQ(0, ccUnserializeAllObjects(&in, &reader)) << cc_get_error().ErrorString.GetCStr();
    return handle;
}

// A static object that a save names by an index outside the game's list (an object the game no longer has: a component
// that the save left out, a longer list that the restore allowed; or a damaged save) registers nothing, and a script
// pointer to it reads as null; the readers indexed the game's lists and handle lists with it unchecked (an inventory item
// was registered at a dummy item instead)
TEST_F(ManagedPool, StaticObjectOutsideTheGamesListsRegistersNothing)
{
    Game &game = Game::Current();
    const ScriptHandles handles_before = game.Handles;
    for (const int index : {5000, -1})
    {
        SCOPED_TRACE(index);
        std::vector<std::pair<const char *, int32_t>> restored;
        const auto restore_simple = [&](auto object, IScriptObject *manager, const char *what)
        {
            object.id = index;
            restored.emplace_back(what, RestoreStaticObject(&object, manager));
        };
        restore_simple(ScriptAudioChannel(), &ccDynamicAudio, "audio channel");
        restore_simple(ScriptDialog(), &ccDynamicDialog, "dialog");
        restore_simple(ScriptGUI(), &ccDynamicGUI, "GUI");
        restore_simple(ScriptHotspot(), &ccDynamicHotspot, "hotspot");
        restore_simple(ScriptInvItem(), &ccDynamicInv, "inventory item");
        restore_simple(ScriptObject(), &ccDynamicObject, "object");
        restore_simple(ScriptRegion(), &ccDynamicRegion, "region");
        restore_simple(ScriptWalkableArea(), &ccDynamicWalkarea, "walkable area");
        restore_simple(ScriptWalkbehind(), &ccDynamicWalkbehind, "walk-behind");
        auto character = std::make_unique<Character>();
        character->ID = index;
        restored.emplace_back("character", RestoreStaticObject(character.get(), &ccDynamicCharacter));
        AudioClip clip;
        clip.ID = index;
        restored.emplace_back("audio clip", RestoreStaticObject(&clip, &ccDynamicAudioClip));
        // a control of a GUI the game lacks, read by its class's manager and by the base type's name
        GUIButton button;
        button.SetParentID(index);
        button.SetID(0);
        restored.emplace_back("button", RestoreStaticObject(&button, &ccDynamicGUIButton));
        restored.emplace_back("GUI control", RestoreStaticObject(&button, &ccDynamicGUIControl));
        for (const auto &[what, handle] : restored)
            EXPECT_EQ(nullptr, pool.HandleToAddress(handle)) << what;
        EXPECT_EQ(handles_before.Characters, game.Handles.Characters);
        EXPECT_EQ(handles_before.Objects, game.Handles.Objects);
        EXPECT_EQ(handles_before.InvItems, game.Handles.InvItems);
        EXPECT_EQ(handles_before.GuiControls, game.Handles.GuiControls);
        EXPECT_EQ(handles_before.AudioClips, game.Handles.AudioClips);
    }
}

// Swap exchanges the objects of two pools: a handle resolves in the pool that took the object and in no other; the
// objects come back with a second swap, with the garbage collector's lists, which still dispose an unreferenced object
TEST_F(ManagedPool, SwapMovesTheObjectsToTheOtherPool)
{
    const DynObjectRef kept = NewObject();
    ccAddObjectReference(kept.Handle());
    const DynObjectRef loose = NewObject(); // no reference: the next collection disposes it
    ManagedObjectPool other;

    pool.Swap(other);
    EXPECT_EQ(nullptr, pool.HandleToAddress(kept.Handle()));
    EXPECT_EQ(0, pool.AddressToHandle(kept.Obj()));
    EXPECT_EQ(kept.Obj(), other.HandleToAddress(kept.Handle()));
    EXPECT_EQ(loose.Handle(), other.AddressToHandle(loose.Obj()));
    // the emptied pool gives handles of its own meanwhile, the same numbers included
    const DynObjectRef aside = NewObject();
    EXPECT_EQ(aside.Obj(), pool.HandleToAddress(aside.Handle()));
    EXPECT_NE(aside.Obj(), other.HandleToAddress(aside.Handle()));
    pool.Reset();

    pool.Swap(other);
    EXPECT_EQ(kept.Obj(), pool.HandleToAddress(kept.Handle()));
    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        ccSerializeAllObjects(&out); // runs the garbage collection
    }
    EXPECT_EQ(nullptr, pool.HandleToAddress(loose.Handle()));
    EXPECT_EQ(kept.Obj(), pool.HandleToAddress(kept.Handle()));
}

// RebindAddress gives an object registered at one address another address, with its handle, references and manager;
// an address that is not registered is refused
TEST_F(ManagedPool, RebindAddressMovesTheObjectToTheNewAddress)
{
    int first = 0;
    int second = 0;
    int unknown = 0;
    const int32_t handle = ccRegisterPersistentObject(&first, &GlobalStaticManager);
    ASSERT_GT(handle, 0);
    EXPECT_TRUE(pool.RebindAddress(&first, &second));
    EXPECT_EQ(&second, pool.HandleToAddress(handle));
    EXPECT_EQ(handle, pool.AddressToHandle(&second));
    EXPECT_EQ(0, pool.AddressToHandle(&first));
    EXPECT_EQ(&GlobalStaticManager, pool.AddressToManager(&second));
    EXPECT_EQ(2, ccAddObjectReference(handle)); // the registration's reference, and this one
    EXPECT_FALSE(pool.RebindAddress(&unknown, &first));
    EXPECT_EQ(0, pool.AddressToHandle(&first));
}
