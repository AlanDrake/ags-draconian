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

#include <memory>

#include "game/common_defines.h"
#include "game/room_limits.h"
#include "game/runtime_defines.h"
#include "gfx/bitmap.h"
#include "gfx/gfx_def.h"
#include "gfx/sprite_cache.h"

namespace AGS
{
namespace Common
{
typedef std::shared_ptr<Common::Bitmap> PBitmap;
class ISpriteUser;
} // namespace Common
namespace Engine
{
struct Texture;
class IDriverDependantBitmap;
class IGraphicsDriver;
class IGraphicShader;
class IShaderInstance;
} // namespace Engine
} // namespace AGS

// Render stage flags, for filtering out certain elements
// during room transitions, capturing screenshots, etc.
// NOTE: these values are matched by ones in a script API,
// if you require a change, make sure the script parameters are converted on function call.
#define RENDER_BATCH_ENGINE_OVERLAY 0x00000001
#define RENDER_BATCH_MOUSE_CURSOR   0x00000002
#define RENDER_BATCH_UI_LAYER       0x00000004
#define RENDER_BATCH_ROOM_LAYER     0x00000008
#define RENDER_BATCH_ALL            0xFFFFFFFF
#define RENDER_SHOT_SKIP_ON_FADE    (RENDER_BATCH_ENGINE_OVERLAY | RENDER_BATCH_MOUSE_CURSOR)

// Converts AGS color index to the actual bitmap color using game's color depth
int MakeColor(int color_index);

class Viewport;
class Camera;
struct EngineServices;
class Game;
class Room;

// Initializes drawing methods and optimisation
void init_draw_method();
// Initializes global game drawing resources
void init_game_drawdata();
// Initializes drawing resources upon entering new room
void init_room_drawdata();
// Disposes resources related to the current drawing methods
void dispose_draw_method();
// Disposes global game drawing resources
void dispose_game_drawdata();
// Disposes any temporary resources on leaving current room
void dispose_room_drawdata();
// Destroys the texture of the room background, if there is one (on unloading the room)
void dispose_room_background_ddb();
// Releases all the cached textures of game objects and other cached data.
// Optionally keeps or resets object subscriptions to sprite changes.
void clear_drawobj_cache(bool keep_sprite_callbacks);
// Releases all the textures used as render targets, if necessary;
// (this is primarily for resetting display mode of certain renderers).
void release_drawobj_rendertargets();
// Updates drawing settings depending on main viewport's size and position on screen
void on_mainviewport_changed();
// Notifies that a new room viewport was created
void on_roomviewport_created(int index);
// Notifies that a new room viewport was deleted
void on_roomviewport_deleted(int index);
// Updates drawing settings if room viewport's position or size has changed
void on_roomviewport_changed(Viewport *view);
// Detects overlapping viewports, starting from the given index in z-sorted array
void detect_roomviewport_overlaps(size_t z_index);
// Updates drawing settings if room camera's size has changed
void on_roomcamera_changed(Camera *cam);
// Marks particular object as need to update the texture
void mark_object_changed(int obj_id);
// Resets drawing index for dynamic objects
// TODO: write a generic drawable/objcache system where each object
// allocates a drawable for itself, and disposes one if being removed.
void reset_drawobj_dynamic_index();
// Assigns drawable object index for this overlay
void add_drawobj_for_overlay(int objnum);
// Resets drawable object for this overlay
void reset_drawobj_for_overlay(int objnum);

// Add a callback to be run when a dynamic sprite is changed
uint32_t add_sprite_changed_callback(int sprnum, AGS::Common::ISpriteUser *user);
// Remove a previously registered sprite changed callback
void remove_sprite_changed_callback(int sprnum, AGS::Common::ISpriteUser *user);
// Replace one sprite callback with another for the given ISpriteUser object
void replace_sprite_changed_callback(int old_sprnum, int new_sprnum, AGS::Common::ISpriteUser *user);
// Marks all game objects which reference this sprite for redraw; does nothing for a game aside
// (Game::IsCurrentAside), whose sprites are drawn nowhere
void notify_sprite_changed(int sprnum, bool deleted);

// Get current texture cache's stats: max size, current normal items size,
// size of locked items (included into cur_size),
// size of external items (excluded from cur_size)
void texturecache_get_state(size_t &max_size, size_t &cur_size, size_t &locked_size, size_t &ext_size);
// Returns current cache size
size_t texturecache_get_size();
// Completely resets texture cache
void texturecache_clear();
// Update shared and cached texture from the sprite's pixels
void update_shared_texture(uint32_t sprite_id);
// Remove a texture from cache
void clear_shared_texture(uint32_t sprite_id);
// Prepares a texture for the given sprite and stores in the cache
std::shared_ptr<AGS::Engine::Texture> texturecache_precache(uint32_t sprite_id);

// Adds a custom shader to the collection at the desired index;
// if there's any shader on that index then it will get disposed of
void add_custom_shader(AGS::Engine::IGraphicShader *shader, uint32_t at_index);
// Gets a custom shader by its index
AGS::Engine::IGraphicShader *get_custom_shader(uint32_t sh_index);
// Deletes a custom shader; this also deletes their instances. Does nothing for a game aside (Game::IsCurrentAside): the
// driver's shaders are the running game's
void delete_custom_shader(uint32_t shader_id);
// Adds a custom shader instance to the collection at the desired index;
// if there's any shader instance on that index then it will get disposed of
void add_shader_instance(AGS::Engine::IShaderInstance *shader_instance, uint32_t at_index);
// Gets a shader instance by its index
AGS::Engine::IShaderInstance *get_shader_instance(uint32_t shinst_index);
// Deletes a custom shader instance; does nothing for a game aside (Game::IsCurrentAside), as delete_custom_shader
void delete_shader_instance(uint32_t shader_inst_id);
// Deletes all custom shaders and their instances
void dispose_all_custom_shaders();

// Initializes a loaded sprite for use in the game, adjusts the sprite flags.
// Returns a resulting bitmap, which may be a new or old bitmap; or null on failure.
// Original bitmap **gets deleted** if a new bitmap had to be created,
// or if failed to properly initialize one.
AGS::Common::Bitmap *initialize_sprite(AGS::Common::sprkey_t index, AGS::Common::Bitmap *image, uint32_t &sprite_flags);
// Run after a sprite was loaded and adjusted for the game
void post_init_sprite(AGS::Common::sprkey_t index);

// marks whole screen as needing a redraw
void invalidate_screen();
// marks certain rectangle on screen as needing a redraw
// in_room flag tells how to interpret the coordinates: as in-room coords or screen viewport coordinates.
void invalidate_rect(int x1, int y1, int x2, int y2, bool in_room);

// Tells that the room background has to be uploaded to the renderer again
void mark_current_background_dirty();

// Avoid freeing and reallocating the memory if possible:
// returns bimp when it already has the requested size and color depth (clipping reset, cleared
// to transparent if asked), otherwise deletes it and returns a new bitmap.
AGS::Common::Bitmap *recycle_bitmap(AGS::Common::Bitmap *bimp, int coldep, int wid, int hit,
                                    bool make_transparent = false);
// Same as above, for a bitmap held by a unique_ptr
void recycle_bitmap(std::unique_ptr<AGS::Common::Bitmap> &bimp, int coldep, int wid, int hit,
                    bool make_transparent = false);
// Updates ddb from the source bitmap, or recreates it if the format does not match (or makes a new one
// if ddb is null); returns the resulting DDB
AGS::Engine::IDriverDependantBitmap *recycle_ddb_bitmap(AGS::Engine::IDriverDependantBitmap *ddb,
                                                        AGS::Common::Bitmap *source, bool opaque = false);
// Same as above for a sprite: a hardware renderer shares the texture cached for sprite_id (source
// is used if the sprite is not in the cache yet), a software one makes a DDB from the bitmap
AGS::Engine::IDriverDependantBitmap *recycle_ddb_sprite(AGS::Engine::IDriverDependantBitmap *ddb, uint32_t sprite_id,
                                                        AGS::Common::Bitmap *source, bool opaque = false);
// Returns ddb if it is a render target of the requested size, otherwise destroys it and creates a new one.
// Takes the services from its caller, which calls it once per GUI or camera in a frame.
AGS::Engine::IDriverDependantBitmap *recycle_render_target(EngineServices &services,
                                                           AGS::Engine::IDriverDependantBitmap *ddb, int width,
                                                           int height, int col_depth, bool opaque = false);

// Draw everything
void render_graphics(AGS::Engine::IDriverDependantBitmap *extra_bitmap = nullptr, int extra_x = 0, int extra_y = 0);
// Construct game scene, scheduling drawing list for the renderer
void construct_game_scene(bool full_redraw = false);
// Construct final game screen elements; updates and draws mouse cursor
void construct_game_screen_overlay(bool draw_cursor = true);
// Construct engine overlay with debugging tools (fps, console)
void construct_engine_overlay();

// Updates the vertical shake offset (game.Play.ShakeScreenOffsetY) for the current game loop
void update_shakescreen();

// Returns the room mask now shown by the debug overlay (kRoomAreaNone if none)
RoomAreaMask get_room_mask_debugmode();
// Shows the given room mask as a semi-transparent debug overlay (kRoomAreaNone hides it)
void debug_draw_room_mask(RoomAreaMask mask);
// Shows the movement path of the given character as a debug overlay (a negative number hides it)
void debug_draw_movelist(int charnum);
// Redraws the debug overlays that change with the game: the walkable areas mask and the movelist
void update_room_debug();
// Draws srcimg onto ds, tinting to the specified level; totally overwrites the destination image.
// Both must have the same color depth, not 8-bit; otherwise warns and copies the source as is.
void tint_image(AGS::Common::Bitmap *ds, AGS::Common::Bitmap *srcimg, int red, int grn, int blu, int light_level,
                int luminance = 255);
// Draws a sprite with the blend mode and alpha; nothing is drawn if alpha is 0 or less
void draw_sprite_support_alpha(AGS::Common::Bitmap *ds, int xpos, int ypos, AGS::Common::Bitmap *image,
                               AGS::Common::BlendMode blend_mode = AGS::Common::kBlend_Normal, int alpha = 0xFF);
// Same as above, for a sprite by its slot number
void draw_sprite_slot_support_alpha(AGS::Common::Bitmap *ds, int xpos, int ypos, int src_slot,
                                    AGS::Common::BlendMode blend_mode = AGS::Common::kBlend_Normal, int alpha = 0xFF);
// CLNUP I'd like to put the default parameters to draw_gui_sprite, but the extern from guiman.h prevents it
// Draws a sprite (by slot or bitmap) for the GUI renderer: blended with alpha if ds is 32-bit,
// with transparency otherwise; nothing is drawn if alpha is 0 or less
void draw_gui_sprite(AGS::Common::Bitmap *ds, int pic, int x, int y, AGS::Common::BlendMode blend_mode);
void draw_gui_sprite(AGS::Common::Bitmap *ds, int x, int y, AGS::Common::Bitmap *sprite,
                     AGS::Common::BlendMode blend_mode = AGS::Common::kBlend_Normal, int alpha = 0xFF);
// Same as draw_gui_sprite, with the sprite flipped as requested
void draw_gui_sprite_flipped(AGS::Common::Bitmap *ds, int pic, int x, int y, AGS::Common::BlendMode blend_mode,
                             AGS::Common::GraphicFlip flip);
void draw_gui_sprite_flipped(AGS::Common::Bitmap *ds, int x, int y, AGS::Common::Bitmap *sprite,
                             AGS::Common::BlendMode blend_mode = AGS::Common::kBlend_Normal, int alpha = 0xFF,
                             AGS::Common::GraphicFlip flip = AGS::Common::kFlip_None);

// Render game on screen
void render_to_screen();
// Gfx driver callback: lets the plugins initialize their graphics hooks for the driver
void GfxDriverOnInitCallback(void *data);
// Gfx driver callback: passes a sprite batch event to the plugin hooks;
// returns true if a plugin handled it (never while no room is loaded)
bool GfxDriverSpriteEvtCallback(int evt, intptr_t data);

// Create the actsps[obj_id] image with the object drawn correctly.
// Returns true if nothing at all has changed and actsps is still
// intact from last time; false otherwise.
// Hardware-accelerated renderers do not require altering the raw bitmap itself,
// so they only detect whether the sprite ID itself has changed.
// Software renderers modify the cached bitmap whenever any visual
// effect changes (scaling, tint, etc).
// * force_software option forces HW renderers to construct the image
// in software mode as well.
bool construct_object_gfx(Game &game, Room &room, EngineServices &services, int obj_id, bool force_software);
// Same as above for a character: creates the actsps image of character char_id
bool construct_char_gfx(Game &game, Room &room, EngineServices &services, int char_id, bool force_software);
// Returns a cached character image prepared for the render
AGS::Common::Bitmap *get_cached_character_image(int char_id);
// Returns a cached object image prepared for the render
AGS::Common::Bitmap *get_cached_object_image(int obj_id);
// Adds a walk-behind sprite to the list for the given slot
// (reuses existing texture if possible)
void add_walkbehind_image(size_t index, AGS::Common::Bitmap *bmp, int x, int y);
// Clears black game borders in legacy letterbox mode (CLNUP?)
void clear_letterbox_borders();

// Draws the outlined text and marks its rectangle as needing a redraw
void draw_and_invalidate_text(AGS::Common::Bitmap *ds, int x1, int y1, int font, color_t text_color, const char *text);

// Applies the game palette to the screen
void setpal();

// Creates bitmap of a format compatible with the gfxdriver;
// if col_depth is 0, uses game's native color depth.
AGS::Common::Bitmap *CreateCompatBitmap(int width, int height, int col_depth = 0);
// The same for a caller that holds the contexts already (a loop)
AGS::Common::Bitmap *CreateCompatBitmap(Game &game, EngineServices &services, int width, int height, int col_depth = 0);
// Performs any kind of conversions over bitmap if they are necessary for it
// to be be used in AGS sprite operations. Returns either old or new bitmap.
// Original bitmap **gets deleted** if a new bitmap had to be created.
// * conv_to_gamedepth - tells whether the sprite has to be matching game's
//   default color depth; otherwise its color depth is to be kept (if possible).
// * make_opaque - for sprites with alpha channel (ARGB) tells to make their
//   alpha fully opaque, if that's necessary for the sprite's use.
// * keep_mask - tells whether to keep mask pixels when converting from another
//   color depth. May be useful to disable mask when the source is a 8-bit
//   palette-based image and the opaque sprite is intended.
// TODO: think if it's logical to merge 'make_opaque' and 'keep_mask'.
AGS::Common::Bitmap *PrepareSpriteForUse(AGS::Common::Bitmap *bitmap, bool conv_to_gamedepth, bool make_opaque = false,
                                         bool keep_mask = true, const RGB *bm_palette = nullptr);
// Same as above, but compatible with std::shared_ptr.
AGS::Common::PBitmap PrepareSpriteForUse(AGS::Common::PBitmap bitmap, bool conv_to_gamedepth, bool make_opaque = false,
                                         bool keep_mask = true, const RGB *bm_palette = nullptr);
// Makes a screenshot corresponding to the last screen render and returns it as a bitmap
// of the requested width and height and game's native color depth.
AGS::Common::Bitmap *CopyScreenIntoBitmap(int width, int height, const Rect *src_rect = nullptr,
                                          bool at_native_res = false, uint32_t batch_skip_filter = 0u);

void CyclePalette(int strt, int eend);
void SetPalRGB(int inndx, int rr, int gg, int bb);
void UpdatePalette();
