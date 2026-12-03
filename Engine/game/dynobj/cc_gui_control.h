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

#include "script/dynobj/cc_ags_dynamic_object.h"

struct CCGUIControl : AGSCCDynamicObject
{
public:
    // return the type name of the object
    const char *GetType() override;
    // Reads a control that a save names by its GUI's index and its own, and registers it under this manager
    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;
    // Reads a control saved under the base type's name, and registers it under the manager of its class
    static void UnserializeAnyClass(int index, AGS::Common::Stream *in);

protected:
    // Calculate and return required space for serialization, in bytes
    size_t CalcSerializeSize(const void *address) override;
    // Write object data into the provided stream
    void Serialize(const void *address, AGS::Common::Stream *out) override;

private:
    // Registers the control under `manager`, or (null) under the manager of its class; a control that the game no
    // longer has registers nothing, as RegisterRestoredStaticObject does
    static void RegisterRestored(int index, int gui_id, int control_id, IScriptObject *manager);
};

//
// Following subclasses are necessary only for GetType() overrides,
// matching type names in script API.
//
struct CCGUIButton final : public CCGUIControl
{
public:
    const char *GetType() override { return "Button"; }
};

struct CCGUIInvWindow final : public CCGUIControl
{
public:
    const char *GetType() override { return "InvWindow"; }
};

struct CCGUILabel final : public CCGUIControl
{
public:
    const char *GetType() override { return "Label"; }
};

struct CCGUIListBox final : public CCGUIControl
{
public:
    const char *GetType() override { return "ListBox"; }
};

struct CCGUISlider final : public CCGUIControl
{
public:
    const char *GetType() override { return "Slider"; }
};

struct CCGUITextBox final : public CCGUIControl
{
public:
    const char *GetType() override { return "TextBox"; }
};
