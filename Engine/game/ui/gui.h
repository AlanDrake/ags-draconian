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

#include "game/dynobj/script_objects.h"
#include "gui/guidefines.h"
#include "gui/guimain.h"

class Game;

// Script API functions of the GUI struct. The Get/Set pairs read and write the GUI property of the same name
// (the Set ones of the colour and padding pair apply to the matching kind of GUI only, see below).
// A ScriptGUI wraps a GUI index; the GUI itself is Game::Guis[sgui->id].
// Returns the same GUI if it is a text window, otherwise nullptr.
ScriptGUI *GUI_AsTextWindow(ScriptGUI *sgui);
int GUI_GetPopupStyle(ScriptGUI *sgui);
void GUI_SetVisible(ScriptGUI *sgui, int is_visible);
int GUI_GetVisible(ScriptGUI *sgui);
int GUI_GetX(ScriptGUI *sgui);
void GUI_SetX(ScriptGUI *sgui, int x);
int GUI_GetY(ScriptGUI *sgui);
void GUI_SetY(ScriptGUI *sgui, int y);
void GUI_SetPosition(ScriptGUI *sgui, int x, int y);
// Sets the size; a side below 1 is raised to 1 with a script warning.
void GUI_SetSize(ScriptGUI *sgui, int width, int height);
int GUI_GetWidth(ScriptGUI *sgui);
int GUI_GetHeight(ScriptGUI *sgui);
// Like SetSize, one side at a time.
void GUI_SetWidth(ScriptGUI *sgui, int new_width);
void GUI_SetHeight(ScriptGUI *sgui, int new_height);
void GUI_SetZOrder(ScriptGUI *sgui, int z);
int GUI_GetZOrder(ScriptGUI *sgui);
void GUI_SetClickable(ScriptGUI *sgui, int clickable);
int GUI_GetClickable(ScriptGUI *sgui);
int GUI_GetID(ScriptGUI *sgui);
// Returns the control with the given index in the GUI, or nullptr if out of range.
AGS::Common::GUIControl *GUI_GetiControls(ScriptGUI *sgui, int idx);
int GUI_GetControlCount(ScriptGUI *sgui);
// Popup Y position: ignored for text windows.
void GUI_SetPopupYPos(ScriptGUI *sgui, int popup_y);
int GUI_GetPopupYPos(ScriptGUI *sgui);
// Opacity is 0-255; other values quit with an error.
void GUI_SetOpacity(ScriptGUI *sgui, int alpha);
int GUI_GetOpacity(ScriptGUI *sgui);
// Centres the GUI in the UI viewport.
void GUI_Centre(ScriptGUI *sgui);
void GUI_SetBackgroundGraphic(ScriptGUI *sgui, int sprite);
int GUI_GetBackgroundGraphic(ScriptGUI *sgui);
void GUI_SetBackgroundColor(ScriptGUI *sgui, int color);
int GUI_GetBackgroundColor(ScriptGUI *sgui);
// Border color: ignored for text windows (the colour is then the text color).
void GUI_SetBorderColor(ScriptGUI *sgui, int color);
int GUI_GetBorderColor(ScriptGUI *sgui);
// Text color: text windows only, ignored for normal GUIs (which read back 0).
void GUI_SetTextColor(ScriptGUI *sgui, int color);
int GUI_GetTextColor(ScriptGUI *sgui);
// Text padding: text windows only, ignored for normal GUIs.
void GUI_SetTextPadding(ScriptGUI *sgui, int padding);
int GUI_GetTextPadding(ScriptGUI *sgui);
// Returns the topmost displayed GUI at the screen position, or nullptr; kHit_Interactable in hit_options
// restricts the test to the clickable GUIs.
ScriptGUI *GUI_GetAtScreenXY(int x, int y, int hit_options);
// Same as GUI_GetAtScreenXY, returns the GUI index or -1.
int GetGUIAt(int x, int y, int hit_options);

// Hides the pop-up GUI if it is the one currently popped up (Game::IfacePopped), and restores the game state
// (unpauses, mouse cursor look) that popping it up changed.
void remove_popup_interface(int gui_id);
// Runs the script handler of a click on a GUI (btn_id < 0: the GUI background) or on one of its controls;
// falls back to the old-style interface_click function when the control has no handler of its own.
void process_interface_click(int gui_id, int btn_id, int mbut);
// Re-sorts game.Play.GuiDrawOrder by z-order (ties by GUI index).
void update_gui_zorder();
// The GUIs' play state of a game that starts or was restored: each control's visual state recalculated and not
// activated, the draw order by z-order (game.Play.GuiDrawOrder), every GUI and control marked for redraw with no
// control under the mouse. Writes the game alone; the game must be the current one.
void ResetGuiState(Game &game);
// Subscribes the game's GUIs, buttons and sliders and the inventory items (for the inventory windows) to the changes of
// the dynamic sprites they show (add_sprite_changed_callback): what the draw module forgets when its caches are cleared
// (clear_drawobj_cache). The game must be the current one.
void RegisterGuiSpriteCallbacks(Game &game);
// Initializes all GUI and controls for runtime state (ResetGuiState), and the GUI module's disabled style from the
// game's option; after a restore (startup false) the GUIs' and the inventory windows' subscriptions to dynamic sprite
// changes too (RegisterGuiSpriteCallbacks). This must be done after creating or loading GUIs.
void prepare_gui_runtime(bool startup);
// Applies the "interface disabled" state to the GUIs: marks them for redraw if the way they look changed.
void update_gui_disabled_status();
// Moves a message position right, if a displayed GUI covers it (not when GUIs are all off).
int adjust_x_for_guis(int x, int y, bool assume_blocking = false);
// Same for the vertical position: moves it down.
int adjust_y_for_guis(int y, bool assume_blocking = false);

// Returns the index of the GUI that is interactable at the position (-1 if none, or all GUIs are off).
int gui_get_interactable(int x, int y);
// Pops up the PopupAtY GUIs the mouse reached; returns the index of the nearest interactable GUI under
// the mouse, or -1.
int gui_on_mouse_move(const int mx, const int my);
// Mouse button is held over a GUI: repeats the activation of a dragged slider.
void gui_on_mouse_hold(const int wasongui, const int wasbutdown);
// Mouse button released over a GUI: runs the click of the activated control and the GUI mouse-up event.
void gui_on_mouse_up(const int wasongui, const int wasbutdown, const int mx, const int my);
// Mouse button pressed over a GUI: lets the control under the mouse react, or runs the GUI's own click handler.
void gui_on_mouse_down(const int gui_id, const int mbut, const int mx, const int my);

// Returns the first enabled, visible text box of a displayed GUI, or nullptr (also when GUIs are disabled).
AGS::Common::GUITextBox *gui_get_active_textbox();

namespace AGS
{
namespace Engine
{
namespace GUIE
{
// Mark all existing GUI for redraw
void MarkAllGUIForUpdate(bool redraw, bool reset_over_ctrl);
// Mark all translatable GUI controls for redraw
void MarkForTranslationUpdate();
// Mark all GUI which use the given font for recalculate/redraw;
// pass -1 to update all the textual controls together
void MarkForFontUpdate(int font);
// Mark labels that acts as special text placeholders for redraw
void MarkSpecialLabelsForUpdate(AGS::Common::GUILabelMacro macro);
// Mark inventory windows for redraw, optionally only ones linked to given character;
// also marks buttons with inventory icon mode;
// pass char_id = -1 to update all inventory windows at once.
void MarkInventoryForUpdate(int char_id, bool is_player);
// Mark all *disabled* GUI controls for redraw;
// this function is used when the "disabled style" changes at runtime
void MarkDisabledGUIForUpdate();
} // namespace GUIE
} // namespace Engine
} // namespace AGS

class ScriptShaderInstance;
struct ScriptUserObject;

// Script API: GUI::set_PopupStyle
void GUI_SetPopupStyle(ScriptGUI *sgui, int popup_style);

// Script API: GUI::get_Shown
bool GUI_GetShown(ScriptGUI *sgui);

// Script API: GUI::GetGraphicPosition^0
void *GUI_GetGraphicPosition(ScriptGUI *sgui);

// Script API: GUI::GetGraphicBoundBox^0
void *GUI_GetGraphicBoundBox(ScriptGUI *sgui);

// Script API: GUI::get_ScriptName
const char *GUI_GetScriptName(ScriptGUI *sgui);

// Script API: GUI::set_Transparency
void GUI_SetTransparency(ScriptGUI *sgui, int trans);

// Script API: GUI::get_Transparency
int GUI_GetTransparency(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_LeftGraphic
int GUI_GetLeftGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_TopLeftGraphic
int GUI_GetTopLeftGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_TopGraphic
int GUI_GetTopGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_TopRightGraphic
int GUI_GetTopRightGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_RightGraphic
int GUI_GetRightGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_BottomRightGraphic
int GUI_GetBottomRightGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_BottomGraphic
int GUI_GetBottomGraphic(ScriptGUI *sgui);

// Script API: TextWindowGUI::get_BottomLeftGraphic
int GUI_GetBottomLeftGraphic(ScriptGUI *sgui);

// Script API: GUI::GetAtScreenXY^2
ScriptGUI *GUI_GetAtScreenXY2(int x, int y);

// Script API: GUI::Click^1
void GUI_Click(ScriptGUI *sgui, int mbut);

// Script API: GUI::ProcessClick^3
void GUI_ProcessClick(int x, int y, int mbut);

// Script API: GUI::get_BlendMode
int GUI_GetBlendMode(ScriptGUI *sgui);

// Script API: GUI::set_BlendMode
void GUI_SetBlendMode(ScriptGUI *sgui, int blend_mode);

// Script API: GUI::get_Shader
ScriptShaderInstance *GUI_GetShader(ScriptGUI *sgui);

// Script API: GUI::set_Shader
void GUI_SetShader(ScriptGUI *sgui, ScriptShaderInstance *shader_inst);

// Script API: GUI::get_Rotation
float GUI_GetRotation(ScriptGUI *sgui);

// Script API: GUI::set_Rotation
void GUI_SetRotation(ScriptGUI *sgui, float rotation);

// Script API: GUI::get_ScaleX
float GUI_GetScaleX(ScriptGUI *sgui);

// Script API: GUI::set_ScaleX
void GUI_SetScaleX(ScriptGUI *sgui, float scale_x);

// Script API: GUI::get_ScaleY
float GUI_GetScaleY(ScriptGUI *sgui);

// Script API: GUI::set_ScaleY
void GUI_SetScaleY(ScriptGUI *sgui, float scale_y);

// Script API: GUI::SetScale
void GUI_SetScale(ScriptGUI *sgui, float scale_x, float scale_y);

// Script API: GUI::GetProperty^1
int GUI_GetProperty(ScriptGUI *sgui, const char *property);

// Script API: GUI::GetTextProperty^1
const char *GUI_GetTextProperty(ScriptGUI *sgui, const char *property);

// Script API: GUI::SetProperty^2
bool GUI_SetProperty(ScriptGUI *sgui, const char *property, int value);

// Script API: GUI::SetTextProperty^2
bool GUI_SetTextProperty(ScriptGUI *sgui, const char *property, const char *value);

// Script API: GUI::GetByName^1, GUI::GetByScriptName^1
ScriptGUI *GUI_GetByName(const char *name);

// Script API: GUI::GetActiveTextInputControl^0
AGS::Common::GUITextBox *GUI_GetActiveTextInputControl();

// Script API: GUI::ScreenToGUIPoint
ScriptUserObject *GUI_ScreenToGUIPoint(ScriptGUI *sgui, int screen_x, int screen_y, bool clip_to_gui);

// Script API: GUI::GUIToScreenPoint
ScriptUserObject *GUI_GUIToScreenPoint(ScriptGUI *sgui, int gui_x, int gui_y, bool clip_to_gui);

// This is an internal script function, and is undocumented.
// It is used by the editor's automatic macro generation.
int FindGUIID(const char *GUIName);
// Sets GUI visible property on
void InterfaceOn(int ifn);
// Sets GUI visible property off
void InterfaceOff(int ifn);

void DisableInterface();
void EnableInterface();
void DisableInterfaceEx(bool update_cursor);
void EnableInterfaceEx(bool update_cursor);
// Returns 1 if user interface is enabled, 0 if disabled
int IsInterfaceEnabled();
void SetTextWindowGUI(int guinum);
