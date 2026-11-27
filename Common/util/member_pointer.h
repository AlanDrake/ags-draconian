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
// The class and the value type of a pointer to a data member, for the templates that take a member as an auto
// parameter (the field tables, the XML readers of the tools, the script binder):
//
//   template <auto Member>
//   void Reset(typename MemberPointer<decltype(Member)>::Class &object);
//
//=============================================================================
#pragma once

namespace AGS
{
namespace Common
{

template <typename M>
struct MemberPointer;
template <typename C, typename V>
struct MemberPointer<V C::*>
{
    using Class = C;
    using Value = V;
};

} // namespace Common
} // namespace AGS
