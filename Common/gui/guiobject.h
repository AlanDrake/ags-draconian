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
// GUIObject is a parent class for GUI and GUI controls.
//
//=============================================================================
#pragma once

#include "game/scripteventtable.h"
#include "gfx/gfx_def.h"
#include "gfx/graphicspace.h"
#include "util/string.h"
#include "util/string_types.h"

namespace AGS
{
namespace Common
{

template <typename T>
struct FieldTable;

// ISpriteUser is an interface for objects that require a notification when
// a dynamic sprite changes, so that they could update themselves on screen.
// TODO: normally this should be a runtime interface, not in Common lib,
// but the GUI classes are currently all in Common. Revise this when there's
// a clear separation between data structs and runtime classes.
class ISpriteUser
{
public:
    virtual void OnSpriteUpdate(int sprite_num) = 0;

protected:
    ISpriteUser() = default;
    virtual ~ISpriteUser() = default;
};

// What the game file holds for every GUI and GUI control
struct GUIObjectDef
{
    int ID = -1;       // GUI object's identifier
    String ScriptName; // script name
    int X = 0;
    int Y = 0;
    int Width = 0;
    int Height = 0;
    int ZOrder = 0;
    int Opacity = 255;
    Common::BlendMode BlendMode = kBlend_Normal;
    ScriptEventTable Events = {};
    // Custom property values that the game file gives the GUI or control
    StringIMap Properties;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIObjectDef> Fields();
};

// What every GUI and GUI control has only during play
struct GUIObjectState
{
    Pointf Scale = Pointf(1.f, 1.f); // x,y scale
    float Rotation = 0.f;            // rotation, in degrees
    int ShaderID = 0;
    int ShaderHandle = 0; // runtime script shader handle
    GraphicSpace Space;   // the object's graphic space, computed from its position, size and transform
    bool Changed = false; // the object has graphically changed recently
    // The custom property values that the script set during play; the game file's are GUIObjectDef::Properties
    StringIMap PropertyOverrides;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIObjectState> Fields();
};

class GUIObject : public ISpriteUser, protected GUIObjectDef, protected GUIObjectState
{
public:
    ~GUIObject() override = default;

    // The record of type R that this object holds (its definition's or its state's fields at one level)
    template <typename R>
    const R &Record() const
    {
        return *this;
    }
    // The same, to change: for the save reader and the tests only
    template <typename R>
    R &MutableRecord()
    {
        return *this;
    }

    // Properties
    const String &GetName() const { return ScriptName; }
    void SetName(const String &name);
    int GetID() const { return ID; }
    void SetID(int id);

    // TODO: the GUI/GUIControl implementations used separate state flag values historically;
    // it's possible to share these, in which case these methods can be made non-virtual and inlined,
    // but that would require updating data formats.
    virtual bool IsClickable() const = 0;
    virtual bool IsEnabled() const = 0;
    virtual bool IsVisible() const = 0;
    virtual void SetClickable(bool on) = 0;
    virtual void SetEnabled(bool on) = 0;
    virtual void SetVisible(bool on) = 0;

    int GetX() const { return X; }
    void SetX(int x);
    int GetY() const { return Y; }
    void SetY(int y);
    Point GetPosition() const { return Point(X, Y); }
    void SetPosition(int x, int y);
    void SetPosition(const Point &pos) { SetPosition(pos.X, pos.Y); }
    int GetWidth() const { return Width; }
    void SetWidth(int width);
    int GetHeight() const { return Height; }
    void SetHeight(int height);
    Size GetSize() const { return Size(Width, Height); }
    void SetSize(int width, int height);
    void SetSize(const Size &sz) { SetSize(sz.Width, sz.Height); }
    Rect GetRect() const { return RectWH(X, Y, Width, Height); }
    Pointf GetScale() const { return Scale; }
    void SetScale(const Pointf &scale) { SetScale(scale.X, scale.Y); }
    void SetScale(float sx, float sy);
    float GetRotation() const { return Rotation; }
    void SetRotation(float degrees);
    int GetOpacity() const { return Opacity; }
    void SetOpacity(int alpha);
    Common::BlendMode GetBlendMode() const { return BlendMode; }
    void SetBlendMode(Common::BlendMode blend_mode);
    int GetShaderID() const { return ShaderID; }
    int GetShaderHandle() const { return ShaderHandle; }
    void SetShader(int shader_id, int shader_handle);
    int GetZOrder() const { return ZOrder; }
    void SetZOrder(int zorder);

    // Script Events
    // Gets a events schema corresponding to this object's type
    virtual const ScriptEventSchema *GetTypeEventSchema() const { return nullptr; }
    // Gets a (optional) script module which contains handlers
    // for this object's events
    const String &GetScriptModule() const { return Events.GetScriptModule(); }
    // Sets a script module for this object's events
    void SetScriptModule(const String &script_module);
    // Provides a script events table
    const ScriptEventTable &GetEvents() const { return Events; }
    ScriptEventTable &GetEvents() { return Events; }
    // Gets a particular event's handler by event's index
    String GetEventHandler(uint32_t event) const;
    // Sets a particular event's handler by event's index;
    // this function succeeds only if this index is found in the events schema
    void SetEventHandler(uint32_t event, const String &fn_name);
    // Remap old-format events into new event table
    virtual void RemapOldEvents();

    // Custom properties: the values that the script set during play
    const StringIMap &GetProperties() const { return Properties; }
    const StringIMap &GetPropertyOverrides() const { return PropertyOverrides; }
    StringIMap &GetPropertyOverrides() { return PropertyOverrides; }

    // Returns GUI object's graphic space params
    inline const GraphicSpace &GetGraphicSpace() const { return Space; }

    // Operations
    // Returns the (untransformed!) visual rectangle of this control,
    // in *relative* coordinates, optionally clipped by the logical size
    virtual Rect CalcGraphicRect(bool /*clipped*/) { return RectWH(0, 0, Width, Height); }

    // Events
    // TODO: get OnKey/Mouse events into this parent class too
    //

    // Notifies this object about a sprite being modified
    void OnSpriteUpdate(int sprite_num) override { /* do nothing */ }

    // Tells if object has graphically changed recently
    bool HasChanged() const { return Changed; }
    // TODO: hide these Mark* methods under protected, they should not be exposed,
    // unless there's a clear need.
    //
    // Marks object as graphically changed.
    // NOTE: this only matters if object's own graphic changes (content, size etc),
    // but not its state (visible) or texture drawing mode (transparency, etc).
    virtual void MarkChanged();
    // Marks object has its position changed, "self_changed" flag tells
    // if the whole object's rectangle has changed (otherwise it's just a x,y change).
    virtual void MarkPositionChanged(bool self_changed, bool transform_changed);
    // Marks object has its visual state changed (transparency, blend mode, etc)
    virtual void MarkVisualStateChanged();
    // Clears changed flag
    virtual void ClearChanged();

    // Recalculate graphic space using current object properties
    void UpdateGraphicSpace();
    // Computes again every field derived from the others, as after a restore, which gives the saved fields alone: here
    // the graphic space; each class adds its own, before its base's (the graphic space measures what the others give)
    virtual void UpdateDerivedValues();

protected:
    GUIObject(const ScriptEventSchema *schema);

    // Object was resized; derived classes may override this and implement
    // their own additional handling
    virtual void OnResized();
};

} // namespace Common
} // namespace AGS
