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
// The field operations (util/field_table.h) of an event table: ScriptEventHandlers, ScriptEventTable, any type derived
// from ScriptEventsBase. A table that has a row includes this header.
//
// The value of an event table is its script module and its handlers' function names, in order. A handler's Enabled and
// Checked are not: they are the engine's cache of whether the function exists in the script, filled during play as the
// handlers are looked up, so two tables that name the same functions are equal whatever was looked up so far.
//
//=============================================================================
#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "game/scripteventtable.h"
#include "util/field_table.h"
#include "util/string.h"

namespace AGS
{
namespace Common
{

// Compared, printed and stored as a list of texts: the script module, then each handler's function name. Alter changes
// the module and each function name, and keeps the count of handlers. Read sets the module and the handlers from a list
// that is not empty.
template <typename V>
struct FieldValue<V, std::enable_if_t<std::is_base_of_v<ScriptEventsBase, V>>>
{
    using Names = std::vector<String>;

    static bool Equal(const V &a, const V &b) { return FieldValue<Names>::Equal(NamesOf(a), NamesOf(b)); }
    static String Print(const V &value) { return FieldValue<Names>::Print(NamesOf(value)); }
    static void Alter(V &value)
    {
        String module = value.GetScriptModule();
        FieldValue<String>::Alter(module);
        value.SetScriptModule(module);
        const std::vector<ScriptEventHandler> handlers = value.GetHandlers();
        for (size_t i = 0; i < handlers.size(); ++i)
        {
            String name = handlers[i].FunctionName;
            FieldValue<String>::Alter(name);
            value.SetHandler(static_cast<uint32_t>(i), name);
        }
    }
    static ValueShape Shape(RecordSchema &schema) { return FieldValue<Names>::Shape(schema); }
    static void Write(const V &value, RecordOutput &out) { FieldValue<Names>::Write(NamesOf(value), out); }
    static void Read(V &value, RecordInput &in, const ValueShape &saved)
    {
        Names names;
        FieldValue<Names>::Read(names, in, saved);
        if (!in.Ok() || names.empty())
            return;
        value.SetScriptModule(names[0]);
        std::vector<ScriptEventHandler> handlers;
        handlers.reserve(names.size() - 1);
        for (size_t i = 1; i < names.size(); ++i)
            handlers.emplace_back(names[i]);
        value.SetHandlers(handlers);
    }

private:
    // The script module, then each handler's function name
    static Names NamesOf(const V &value)
    {
        const std::vector<ScriptEventHandler> handlers = value.GetHandlers();
        Names names;
        names.reserve(handlers.size() + 1);
        names.push_back(value.GetScriptModule());
        for (const ScriptEventHandler &handler : handlers)
            names.push_back(handler.FunctionName);
        return names;
    }
};

} // namespace Common
} // namespace AGS
