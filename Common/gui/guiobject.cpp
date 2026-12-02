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
#include "gui/guiobject.h"

#include "game/script_event_fields.h"
#include "gui/guimain.h"
#include "util/field_table.h"

namespace AGS
{
namespace Common
{

namespace
{

// The GUI's roles are those of a game's GUIs and controls in play. FromDefinition: the game file gives it and nothing
// changes it during play, the event table among them: a restore reads the saved rows into a GUI that the game's start
// copied from the definition.
constexpr FieldRow<GUIObjectDef> kGUIObjectDefFields[] = {
    Field<&GUIObjectDef::ID>("ID", FieldRole::FromDefinition),
    Field<&GUIObjectDef::ScriptName>("ScriptName", FieldRole::FromDefinition),
    Field<&GUIObjectDef::X>("X"),
    Field<&GUIObjectDef::Y>("Y"),
    Field<&GUIObjectDef::Width>("Width"),
    Field<&GUIObjectDef::Height>("Height"),
    Field<&GUIObjectDef::ZOrder>("ZOrder"),
    Field<&GUIObjectDef::Opacity>("Opacity"),
    Field<&GUIObjectDef::BlendMode>("BlendMode"),
    Field<&GUIObjectDef::Events>("Events", FieldRole::FromDefinition),
    Field<&GUIObjectDef::Properties>("Properties", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kGUIObjectDefFields), "GUIObjectDef: a field has no row in kGUIObjectDefFields");

constexpr FieldRow<GUIObjectState> kGUIObjectStateFields[] = {
    Field<&GUIObjectState::Scale>("Scale"),
    Field<&GUIObjectState::Rotation>("Rotation"),
    Field<&GUIObjectState::ShaderID>("ShaderID"),
    Field<&GUIObjectState::ShaderHandle>("ShaderHandle"),
    // computed from the fields above (UpdateGraphicSpace); a GraphicSpace has no value operations yet, so an opaque row
    OpaqueField<&GUIObjectState::Space>("Space"),
    Field<&GUIObjectState::Changed>("Changed", FieldRole::Transient),
    Field<&GUIObjectState::PropertyOverrides>("PropertyOverrides"),
};
static_assert(FieldsCoverStruct(kGUIObjectStateFields), "GUIObjectState: a field has no row in kGUIObjectStateFields");

} // namespace

FieldTable<GUIObjectDef> GUIObjectDef::Fields()
{
    return {"GUIObjectDef", kGUIObjectDefFields};
}

FieldTable<GUIObjectState> GUIObjectState::Fields()
{
    return {"GUIObjectState", kGUIObjectStateFields};
}

GUIObject::GUIObject(const ScriptEventSchema *schema)
{
    Events = ScriptEventTable(schema);
    UpdateGraphicSpace();
}

void GUIObject::SetName(const String &name)
{
    ScriptName = name;
}

void GUIObject::SetID(int id)
{
    ID = id;
}

void GUIObject::SetX(int x)
{
    SetPosition(x, Y);
}

void GUIObject::SetY(int y)
{
    SetPosition(X, y);
}

void GUIObject::SetPosition(int x, int y)
{
    if (X != x || Y != y)
    {
        X = x;
        Y = y;
        UpdateGraphicSpace();
        MarkPositionChanged(false, false);
    }
}

void GUIObject::SetWidth(int width)
{
    SetSize(width, Height);
}

void GUIObject::SetHeight(int height)
{
    SetSize(Width, height);
}

void GUIObject::SetSize(int width, int height)
{
    if (Width != width || Height != height)
    {
        Width = width;
        Height = height;
        OnResized();
    }
}

void GUIObject::SetScale(float sx, float sy)
{
    const auto scale = Pointf(sx, sy);
    if (Scale != scale)
    {
        Scale = Pointf(sx, sy);
        UpdateGraphicSpace();
        MarkPositionChanged(false, true);
    }
}

void GUIObject::SetRotation(float degrees)
{
    Rotation = Math::ClampAngle360(degrees);
    UpdateGraphicSpace();
    MarkPositionChanged(false, true);
}

void GUIObject::SetZOrder(int zorder)
{
    ZOrder = zorder;
}

void GUIObject::SetOpacity(int opacity)
{
    if (Opacity != opacity)
    {
        Opacity = opacity;
        MarkVisualStateChanged(); // for software mode
    }
}

void GUIObject::SetBlendMode(Common::BlendMode blend_mode)
{
    if (BlendMode != blend_mode)
    {
        BlendMode = blend_mode;
        MarkVisualStateChanged(); // for software mode
    }
}

void GUIObject::SetShader(int shader_id, int shader_handle)
{
    ShaderID = shader_id;
    ShaderHandle = shader_handle;
}

void GUIObject::SetScriptModule(const String &script_module)
{
    Events.SetScriptModule(script_module);
}

String GUIObject::GetEventHandler(uint32_t event) const
{
    return Events.GetHandler(event).FunctionName;
}

void GUIObject::SetEventHandler(uint32_t event, const String &fn_name)
{
    Events.SetHandler(event, fn_name);
}

void GUIObject::RemapOldEvents()
{
    // Do nothing here at a time, because GUI objects only had literally 1 event,
    // and it remains at the same index 0 for now.
}

void GUIObject::OnResized()
{
    UpdateGraphicSpace();
    MarkPositionChanged(true, false);
}

void GUIObject::MarkChanged()
{
    Changed = true;
}

void GUIObject::MarkPositionChanged(bool self_changed, bool transform_changed)
{
    Changed |= self_changed || (transform_changed && GUI::Context.SoftwareRender);
}

void GUIObject::MarkVisualStateChanged()
{
    // Do nothing in the base class, but child classes may implement this differently
}

void GUIObject::ClearChanged()
{
    Changed = false;
}

void GUIObject::UpdateGraphicSpace()
{
    Rect g_rc = CalcGraphicRect(GUI::Options.ClipControls);
    Space = GraphicSpace(X, Y, Pointf(0.f, 0.f),    // origin
                         Size(Width, Height),       // source sprite size
                         g_rc,                      // real graphical aabb (maybe with extra offsets)
                         Scale.X, Scale.Y, Rotation // transforms
    );
}

void GUIObject::UpdateDerivedValues()
{
    UpdateGraphicSpace();
}

} // namespace Common
} // namespace AGS
