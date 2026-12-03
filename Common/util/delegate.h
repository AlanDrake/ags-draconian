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
// Delegate class lets subscribe multiple functions, and call them all in a
// sequence with the same list of arguments.
//
// The registered callback is identified by a pair of a internal ID ("handle"),
// and optionally - a "user object" pointer, either of which may be used to
// unsubscribe this callback later.
//
// Because there may be multiple subscribers and callbacks, this delegate's
// function types cannot have any return value. If it's essential to receive
// a result, then it should be wrapped into one of the parameters.
//
// TODO: Currently the delegate is implemented in a pretty naive way,
// could be improved and expanded later. A notable restriction is that
// you must use the separate ObjectDelegate class if you plan registering
// class methods as callbacks.
//
//=============================================================================
#pragma once

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <functional>
#include <vector>

namespace AGS
{
namespace Common
{

template <class TObject, class... Args>
class DelegateBase
{
public:
    typedef DelegateBase<Args...> Type;
    typedef uint32_t Handle;
    typedef std::function<void(Args...)> Function;
    typedef std::pair<std::pair<Handle, TObject *>, Function> Callback;

    bool HasCallbacks() const { return !_callbacks.empty(); }

    // Returns the Handle that identifies the callback when unsubscribing
    Handle Add(Function func)
    {
        const Handle handle = ++_handleCounter;
        if (_handleCounter == 0u)
            _handleCounter++;
        _callbacks.push_back(Callback(std::make_pair(handle, nullptr), func));
        return handle;
    }

    // The user object identifies the callback too; if it is already registered, no second callback is added and
    // the existing Handle is returned. A null user object adds nothing and returns 0.
    Handle Add(Function func, TObject *user_object)
    {
        assert(user_object);
        if (!user_object)
            return 0u;

        auto it = std::find_if(_callbacks.begin(), _callbacks.end(), CallbackFinder(user_object));
        if (it != _callbacks.end())
            return it->first.first; // callback key exists

        const Handle handle = ++_handleCounter;
        if (_handleCounter == 0u)
            _handleCounter++;
        _callbacks.push_back(Callback(std::make_pair(handle, user_object), func));
        return handle;
    }

    void Remove(Handle handle)
    {
        assert(handle > 0u);
        if (handle == 0u)
            return;

        auto it = std::find_if(_callbacks.begin(), _callbacks.end(), CallbackFinder(handle));
        if (it != _callbacks.end())
            _callbacks.erase(it);
    }

    void Remove(TObject *user_object)
    {
        assert(user_object);
        if (!user_object)
            return;

        auto it = std::find_if(_callbacks.begin(), _callbacks.end(), CallbackFinder(user_object));
        if (it != _callbacks.end())
            _callbacks.erase(it);
    }

    void Clear() { _callbacks.clear(); }

    void Call(Args... args)
    {
        for (auto &c : _callbacks)
            c.second(std::forward<Args>(args)...);
    }

    inline operator bool() const { return HasCallbacks(); }

    inline void operator()(Args... args) { Call(std::forward<Args>(args)...); }

protected:
    struct CallbackFinder
    {
    public:
        CallbackFinder(Handle handle) : _handle(handle) {}
        CallbackFinder(TObject *object) : _object(object) {}
        bool operator()(const Callback &c) const
        {
            return (_handle != 0u && c.first.first == _handle) || (_object && c.first.second == _object);
        }

    private:
        Handle _handle = 0u;
        TObject *_object = nullptr;
    };

    std::vector<Callback> _callbacks;
    Handle _handleCounter = 0u;
};

template <class... Args>
class Delegate : public DelegateBase<void, Args...>
{
    typedef DelegateBase<void, Args...> BaseType;
};

template <class TObject, class... Args>
class ObjectDelegate : protected DelegateBase<TObject, TObject *, Args...>
{
public:
    typedef DelegateBase<TObject, TObject *, Args...> BaseType;
    typedef typename BaseType::Handle Handle;
    typedef typename BaseType::Function Function;

    bool HasCallbacks() const { return BaseType::HasCallbacks(); }

    // The object is passed to the callback as its first argument
    Handle Add(TObject *object, Function func) { return BaseType::Add(func, object); }

    void Remove(Handle handle) { BaseType::Remove(handle); }

    void Remove(TObject *object) { BaseType::Remove(object); }

    void Clear() { BaseType::Clear(); }

    void Call(Args... args)
    {
        for (auto &c : BaseType::_callbacks)
            c.second(c.first.second, std::forward<Args>(args)...);
    }

    inline operator bool() const { return BaseType::HasCallbacks(); }

    inline void operator()(Args... args) { Call(std::forward<Args>(args)...); }
};

} // namespace Common
} // namespace AGS
