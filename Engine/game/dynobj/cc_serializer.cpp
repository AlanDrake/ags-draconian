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
#include "game/dynobj/cc_serializer.h"

#include <cassert>
#include <cstring>

#include "debug/debug_log.h"
#include "game/dynobj/all_dynamic_classes.h"
#include "game/dynobj/all_script_classes.h"
#include "game/dynobj/script_camera.h"
#include "game/dynobj/script_file.h"
#include "game/dynobj/script_joystick.h"
#include "game/dynobj/script_motion_path.h"
#include "game/dynobj/script_shader.h"
#include "game/dynobj/script_viewport.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_init.h"
#include "game/lib/script_containers.h"
#include "game/ui/gui.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/script_user_object.h"
#include "util/memory_compat.h"
#include "util/memorystream.h"

using namespace AGS::Common;

// *** De-serialization of script objects

bool AGSDeSerializer::Unserialize(int index, const char *object_type, const char *serialized_data, int data_size)
{
    if (data_size < 0)
    {
        cc_error("invalid data size (%d) for object type '%s'", data_size, object_type);
        return false;
    }
    // Note that while our builtin classes may accept Stream object,
    // classes registered by plugin cannot, because streams are not (yet)
    // part of the plugin API.
    size_t data_sz = static_cast<size_t>(data_size);
    assert(data_sz <= INT32_MAX); // dynamic object API does not support size > int32
    Stream mems(std::make_unique<MemoryStream>(reinterpret_cast<const uint8_t *>(serialized_data), data_size));

    // TODO: consider this: there are object types that are part of the
    // script's foundation, because they are created by the bytecode ops:
    // such as DynamicArray and UserObject. *Maybe* these should be moved
    // to certain "base serializer" class which guarantees their restoration.
    //
    // TODO: should we support older save versions here (DynArray, UserObj)?
    // might have to use older class names to distinguish save formats
    if (strcmp(object_type, CCDynamicArray::TypeName) == 0)
    {
        globalDynamicArray.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, ScriptUserObject::TypeName) == 0)
    {
        globalDynamicStruct.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "GUIObject") == 0 || // old historical name
             strcmp(object_type, "GUIControl") == 0)
    {
        UnserializeGUIControl(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Button") == 0)
    {
        ccDynamicGUIButton.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "InvWindow") == 0)
    {
        ccDynamicGUIInvWindow.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Label") == 0)
    {
        ccDynamicGUILabel.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "ListBox") == 0)
    {
        ccDynamicGUIListBox.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Slider") == 0)
    {
        ccDynamicGUISlider.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "TextBox") == 0)
    {
        ccDynamicGUITextBox.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Character") == 0)
    {
        ccDynamicCharacter.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Hotspot") == 0)
    {
        ccDynamicHotspot.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Region") == 0)
    {
        ccDynamicRegion.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "WalkableArea") == 0)
    {
        ccDynamicWalkarea.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Walkbehind") == 0)
    {
        ccDynamicWalkbehind.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Inventory") == 0)
    {
        ccDynamicInv.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Dialog") == 0)
    {
        ccDynamicDialog.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "GUI") == 0)
    {
        ccDynamicGUI.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "TextWindowGUI") == 0)
    {
        ccDynamicTextWindowGUI.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Object") == 0)
    {
        ccDynamicObject.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "String") == 0)
    {
        myScriptStringImpl.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "File") == 0)
    {
        // files cannot be restored properly -- so just recreate
        // the object; attempting any operations on it will fail
        sc_File *scf = new sc_File();
        ccRegisterUnserializedObject(index, scf, scf);
    }
    else if (strcmp(object_type, "Overlay") == 0)
    {
        ScriptOverlay *scf = new ScriptOverlay();
        scf->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "DateTime") == 0)
    {
        ScriptDateTime *scf = new ScriptDateTime();
        scf->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "ViewFrame") == 0)
    {
        ScriptViewFrame *scf = new ScriptViewFrame();
        scf->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "DynamicSprite") == 0)
    {
        ScriptDynamicSprite *scf = new ScriptDynamicSprite();
        scf->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "DrawingSurface") == 0)
    {
        ScriptDrawingSurface *surface = new ScriptDrawingSurface();
        surface->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "DialogOptionsRendering") == 0 || // old historical name
             strcmp(object_type, "DialogOptionsRenderingInfo") == 0)
    {
        // We do not restore DialogOptionsRendering object, so register a dummy obj instead
        ScriptDialogOptionsRendering *dopts_render = new ScriptDialogOptionsRendering();
        ccRegisterUnserializedObject(index, dopts_render, dopts_render);
    }
    else if (strcmp(object_type, "StringDictionary") == 0 || // old historical name
             strcmp(object_type, "Dictionary") == 0)
    {
        Dict_Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "StringSet") == 0 || // old historical name
             strcmp(object_type, "Set") == 0)
    {
        Set_Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Viewport2") == 0 || // old name (used for wrong reasons)
             strcmp(object_type, "Viewport") == 0)
    {
        Viewport_Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Camera2") == 0 || // old name (used for wrong reasons)
             strcmp(object_type, "Camera") == 0)
    {
        Camera_Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "AudioChannel") == 0)
    {
        ccDynamicAudio.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "AudioClip") == 0)
    {
        ccDynamicAudioClip.Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "Joystick") == 0)
    {
        // joysticks cannot be restored properly, any operation will fail
        auto *scj = new ScriptJoystick();
        ccRegisterUnserializedObject(index, scj, scj);
    }
    else if (strcmp(object_type, "MotionPath") == 0)
    {
        ScriptMotionPath *sc_path = new ScriptMotionPath();
        sc_path->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "ShaderProgram") == 0)
    {
        ScriptShaderProgram *sc_shader = new ScriptShaderProgram();
        sc_shader->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "ShaderInstance") == 0)
    {
        ScriptShaderInstance *sc_shinst = new ScriptShaderInstance();
        sc_shinst->Unserialize(index, &mems, data_sz);
    }
    else if (strcmp(object_type, "AnimatedOverlay") == 0)
    {
        ScriptAnimatedOverlay *sc_aover = new ScriptAnimatedOverlay();
        sc_aover->Unserialize(index, &mems, data_sz);
    }
    else
    {
        // check if the type is read by a plugin
        for (const auto &pr : pluginReaders)
        {
            if (pr.Type == object_type)
            {
                pr.Reader->Unserialize(index, serialized_data, data_size);
                return true;
            }
        }
        // a type of a plugin that is not loaded, or not a type at all
        cc_error("unknown object type '%s'", object_type);
        return false;
    }
    return true;
}

int AGSDeSerializer::RegisterGUIControl(int index, int guinum, int objnum)
{
    Game &game = Game::Current();
    GUIControl *obj = game.Guis[guinum].GetControl(objnum);
    switch (game.Guis[guinum].GetControlType(objnum))
    {
    case kGUIButton: return ccRegisterUnserializedPersistentObject(index, obj, &ccDynamicGUIButton);
    case kGUILabel: return ccRegisterUnserializedPersistentObject(index, obj, &ccDynamicGUILabel);
    case kGUIInvWindow: return ccRegisterUnserializedPersistentObject(index, obj, &ccDynamicGUIInvWindow);
    case kGUISlider: return ccRegisterUnserializedPersistentObject(index, obj, &ccDynamicGUISlider);
    case kGUITextBox: return ccRegisterUnserializedPersistentObject(index, obj, &ccDynamicGUITextBox);
    case kGUIListBox: return ccRegisterUnserializedPersistentObject(index, obj, &ccDynamicGUIListBox);
    default:
        assert(false); /* should not happen */
        return 0;
    }
}

void AGSDeSerializer::UnserializeGUIControl(int index, AGS::Common::Stream *in, size_t data_sz)
{
    int guinum = in->ReadInt32();
    int objnum = in->ReadInt32();
    int handle = RegisterGUIControl(index, guinum, objnum);
    (Game::Current().Handles.GuiControls[guinum])[objnum] = handle;
}
