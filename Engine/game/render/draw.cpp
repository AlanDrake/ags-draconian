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
#include "game/render/draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "device/sys_events.h"
#include "font/fonts.h"
#include "game/character_def.h"
#include "game/dialog/display.h"
#include "game/dynobj/script_system.h"
#include "game/event.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/lib/string.h"
#include "game/render/draw_software.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/render/shader_script.h"
#include "game/runtime_defines.h"
#include "game/script.h"
#include "game/system.h"
#include "game/ui/gui.h"
#include "game/ui/mouse.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/move_list.h"
#include "game/world/object.h"
#include "game/world/region.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_object.h"
#include "game/world/room_state.h"
#include "game/world/view_frame.h"
#include "game/world/walk_behind.h"
#include "game/world/walkable_area.h"
#include "gfx/ali3dexception.h"
#include "gfx/blender.h"
#include "gfx/gfx_util.h"
#include "gfx/graphicsdriver.h"
#include "gfx/sprite_cache.h"
#include "gui/guicontrol.h"
#include "gui/guimain.h"
#include "main/game_run.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "platform/platform.h"
#include "plugin/plugin_engine.h"
#include "util/common.h"
#include "util/compress.h"
#include "util/delegate.h"

using namespace AGS;
using namespace AGS::Common;
using namespace AGS::Engine;


// SpriteNotifyControl is used to report dynamic sprite change (or deletion)
// to all of its users. This report is done two ways:
// 1. By resetting a "notification mark", which is simply a shared integer
// holding sprite's ID. When it's reset to "invalid value" that signifies
// that the sprite just got edited or removed.
// 2. By broadcasting a "sprite updated" event through the delegate object.
struct SpriteNotifyControl
{
    ObjectDelegate<ISpriteUser, sprkey_t> SpriteUpdated;
    std::shared_ptr<uint32_t> NotifyMark;

    SpriteNotifyControl(uint32_t sprite_id) : NotifyMark(new uint32_t(sprite_id)) {}

    SpriteNotifyControl(std::shared_ptr<uint32_t> notify_mark) : NotifyMark(notify_mark) {}
};

// TODO: refactor the draw unit into a virtual interface with
// two implementations: for software and video-texture render,
// instead of checking whether the current method is "software".
struct DrawState
{
    // Whether we should use software rendering methods
    // (aka raw draw), as opposed to video texture transform & fx
    bool SoftwareRender = false;
    // Whether we should redraw whole game screen each frame
    bool FullFrameRedraw = false;
    // Walk-behinds representation
    WalkBehindMethodEnum WalkBehindMethod = DrawAsSeparateSprite;

    // The base of DrawIndex range that may be allocated to dynamically
    // created objects; set after initing static game objects.
    uint32_t FixedDrawIndexBase = 0u;
    // Next allocated DrawIndex index
    uint32_t NextDrawIndex = 0u;

    // A map of "control blocks" per each sprite which is used when preparing
    // object textures. A "control block" holds an integer which lets to check
    // whether the object texture is in sync with the sprite.
    // When the dynamic sprite is updated or deleted,
    // the control block is marked as invalid and removed from the map;
    // but certain objects may keep the shared ptr to the old block with
    // "invalid" mark, thus they know that they must reset their texture.
    //
    // TODO: investigate an alternative of having a equivalent of
    // "shared texture" with sprite ID ref in Software renderer too,
    // which would allow to use same method of testing DDB ID for both
    // kinds of renderers, thus saving on 1 extra notification mechanism.
    std::unordered_map<sprkey_t, SpriteNotifyControl> SpriteNotifyMap;
};

DrawState drawstate;

IDriverDependantBitmap *blankImage = nullptr;
IDriverDependantBitmap *blankSidebarImage = nullptr;

// ObjTexture is a helper struct that pairs a raw bitmap with
// a renderer's texture and an optional position
struct ObjTexture
{
    // Sprite ID
    uint32_t SpriteID = UINT32_MAX;
    // DrawIndex is a persistent arbitrary number allocated for the drawable object,
    // that is used to resolve z-sorting in case of equal z;
    // this is meant to keep object's sorting order fixed, and avoid random sorting
    // swaps when the list of objects changes.
    uint32_t DrawIndex = 0u;
    // Raw bitmap; used for software render mode,
    // or when particular object types require generated image.
    std::unique_ptr<Bitmap> Bmp;
    // Intermediate raw bitmaps; used in software render mode
    // when the bitmap must pass multiple transformations.
    std::unique_ptr<Bitmap> TempBmp[2];
    // Corresponding texture, created by renderer
    IDriverDependantBitmap *Ddb = nullptr;
    // Sprite notification mark: becomes invalid to notify an updated
    // or deleted sprite
    std::shared_ptr<uint32_t> SpriteNotify;
    // Sprite's position
    Point Pos;
    // Texture's offset, *relative* to the logical sprite's position;
    // may be used in case the texture's size is different for any reason
    Point Off;

    ObjTexture() = default;
    ObjTexture(uint32_t sprite_id, Bitmap *bmp, IDriverDependantBitmap *ddb, int x, int y, int xoff = 0, int yoff = 0)
        : SpriteID(sprite_id),
          Bmp(bmp),
          Ddb(ddb),
          Pos(x, y),
          Off(xoff, yoff)
    {
    }
    ObjTexture(ObjTexture &&o) { *this = std::move(o); }
    ~ObjTexture()
    {
        EngineServices &services = EngineServices::Current();
        Bmp.reset();
        if (Ddb)
        {
            assert(services.GfxDriver);
            services.GfxDriver->DestroyDDB(Ddb);
        }
    }

    // Tests if the sprite change was notified
    inline bool IsChangeNotified() const { return SpriteNotify && (*SpriteNotify != SpriteID); }

    ObjTexture &operator=(ObjTexture &&o)
    {
        EngineServices &services = EngineServices::Current();
        SpriteID = o.SpriteID;
        DrawIndex = o.DrawIndex;
        if (Ddb)
        {
            assert(services.GfxDriver);
            services.GfxDriver->DestroyDDB(Ddb);
        }
        Bmp = std::move(o.Bmp);
        Ddb = o.Ddb;
        o.Ddb = nullptr;
        Pos = o.Pos;
        Off = o.Off;
        return *this;
    }
};

// ObjectCache stores cached object data, used to determine
// if active sprite / texture should be reconstructed
struct ObjectCache
{
#if (AGS_PLATFORM_DEBUG)
    String tag;
#endif

    std::unique_ptr<Bitmap> image;
    int sppic = 0;
    // TODO: pickout tint settings, maybe even share with Char/Obj structs,
    // if plugin API permits!
    short tintr = 0, tintg = 0, tintb = 0, tintamnt = 0, tintlight = 0;
    short lightlev = 0, zoom = 0;
    float rotation = 0.f;
    float pivotx = 0.f, pivoty = 0.f;
    GraphicFlip flip = kFlip_None;
    int x = 0, y = 0;

    ObjectCache() = default;
    ObjectCache(int pic_, int tintr_, int tintg_, int tintb_, int tint_amnt_, int tint_light_, int light_, int zoom_,
                float rotation_, GraphicFlip flip_, int posx_, int posy_)
        : sppic(pic_),
          tintr(tintr_),
          tintg(tintg_),
          tintb(tintb_),
          tintamnt(tint_amnt_),
          tintlight(tint_light_),
          lightlev(light_),
          zoom(zoom_),
          rotation(rotation_),
          flip(flip_),
          x(posx_),
          y(posy_)
    {
    }
};

//
// TextureCache class stores textures created by the GraphicsDriver from plain bitmaps.
// Consists of two parts:
// * A long-term MRU cache, which keeps texture data even when it's not in immediate use,
//   and disposes less used textures to free space when reaching the configured mem limit.
// * A short-term cache of texture references, which keeps only weak refs to the textures
//   that are currently in use. This short-term cache lets to keep reusing same texture
//   so long as there's at least one object on screen that uses it.
// NOTE: because of this two-component structure, TextureCache has to override
// number of ResourceCache's parent methods. This design may probably be improved.
// The textures are made from the raw sprites of EngineServices::Sprites, which also loads them
// from the asset file.
class TextureCache : public ResourceCache<uint32_t, std::shared_ptr<Texture>>
{
public:
    TextureCache() = default;
    virtual ~TextureCache() = default;

    // Gets existing texture from either MRU cache, or short-term cache
    const std::shared_ptr<Texture> Get(const uint32_t &sprite_id)
    {
        assert(sprite_id != UINT32_MAX); // only valid sprite IDs may be stored
        if (sprite_id == UINT32_MAX)
            return nullptr;

        // Begin getting texture data, first check the MRU cache
        auto txdata = ResourceCache::Get(sprite_id);
        if (txdata)
            return txdata;

        // If not found in MRU cache, try the short-term cache, which
        // may still hold it so long as there are active textures on screen
        const auto found = _txRefs.find(sprite_id);
        if (found != _txRefs.end())
        {
            txdata = found->second.lock();
            // If found, then cache the texture again, and return
            if (txdata)
            {
                Put(sprite_id, txdata);
                return txdata;
            }
        }
        return nullptr;
    }

    // Gets existing texture, or load a sprite and create texture from it;
    // optionally, if "source" bitmap is provided, then use it
    std::shared_ptr<Texture> GetOrLoad(uint32_t sprite_id, Bitmap *source, bool opaque)
    {
        EngineServices &services = EngineServices::Current();
        assert(sprite_id != UINT32_MAX); // only valid sprite IDs may be stored
        if (sprite_id == UINT32_MAX)
            return nullptr;

        // Try getting existing texture first
        auto txdata = Get(sprite_id);
        if (txdata)
            return txdata;

        // If not in any cache, then try loading the sprite's bitmap,
        // and create a texture data from it
        Bitmap *bitmap = source;
        std::unique_ptr<Bitmap> tmp_source;
        if (!source)
        {
            // Following is a logic of not keeping raw sprite in the cache,
            // and thus potentially saving much RAM.
            // - if texture cache's capacity is > 3/4 of raw sprite cache,
            //   then there's little to no practical reason to keep a raw image.
            // This may be adjusted, or added more rules, as seems necessary.
            bool skip_rawcache = GetMaxCacheSize() > (3 * (services.Sprites.GetMaxCacheSize() / 4));

            if (services.Sprites.IsSpriteLoaded(sprite_id) || !skip_rawcache)
            { // if it's already there, or we are not allowed to skip, then cache normally
                bitmap = services.Sprites[sprite_id];
            }
            else
            { // if skipping, ask it to only load, but not keep in raw cache
                tmp_source = services.Sprites.LoadSpriteNoCache(sprite_id);
                bitmap = tmp_source.get();
            }
            if (!bitmap)
                return nullptr;
        }

        txdata.reset(services.GfxDriver->CreateTexture(bitmap, kTxFlags_Opaque * opaque));
        if (!txdata)
            return nullptr;

        txdata->ID = sprite_id;
        _txRefs[sprite_id] = txdata;
        Put(sprite_id, txdata);
        return txdata;
    }

    // Deletes the cached item
    void Dispose(const uint32_t &sprite_id)
    {
        assert(sprite_id != UINT32_MAX); // only valid sprite IDs may be stored
        // Reset sprite ID for any remaining shared txdata
        DetachSharedTexture(sprite_id);
        ResourceCache::Dispose(sprite_id);
    }

    // Empties both caches, and detaches every texture still alive from its sprite: the holders of one make it again
    // (a device made again emptied them all)
    void DetachAll()
    {
        for (auto &ref : _txRefs)
        {
            if (auto txdata = ref.second.lock())
                txdata->ID = UINT32_MAX;
        }
        _txRefs.clear();
        Clear();
    }

    // Removes the item from the cache and returns to the caller.
    std::shared_ptr<Texture> Remove(const uint32_t &sprite_id)
    {
        assert(sprite_id != UINT32_MAX); // only valid sprite IDs may be stored
        // Reset sprite ID for any remaining shared txdata
        DetachSharedTexture(sprite_id);
        return ResourceCache::Remove(sprite_id);
    }

private:
    size_t CalcSize(const std::shared_ptr<Texture> &item) override
    {
        assert(item);
        return item ? item->GetMemSize() : 0u;
    }

    // Marks a shared texture with the invalid sprite ID,
    // this logically disconnects this texture from the cache,
    // and the game objects will be forced to recreate it on the next update
    void DetachSharedTexture(uint32_t sprite_id)
    {
        const auto found = _txRefs.find(sprite_id);
        if (found != _txRefs.end())
        {
            auto txdata = found->second.lock();
            if (txdata)
                txdata->ID = UINT32_MAX;
            _txRefs.erase(sprite_id);
        }
    }

    // Texture short-term cache:
    // - caches textures while they are in the immediate use;
    // - this lets to share same texture data among multiple sprites on screen.
    typedef std::weak_ptr<Texture> TexDataRef;
    std::unordered_map<uint32_t, TexDataRef> _txRefs;
} texturecache;

// actsps is used for temporary storage of the bitmap and texture
// of the latest version of the sprite (room objects and characters);
// objects sprites begin with index 0, characters are after ACTSP_OBJSOFF
std::vector<ObjTexture> actsps;
// Walk-behind textures (3D renderers only)
std::vector<ObjTexture> walkbehindobj;
// GUI surfaces
std::vector<ObjTexture> guibg;
// Temp GUI surfaces, in case GUI have to be transformed in software drawing mode
std::vector<std::unique_ptr<Bitmap>> guihelpbg;
// GUI render targets, for rendering all controls on same texture buffer
std::vector<IDriverDependantBitmap *> gui_render_tex;
// GUI control surfaces
std::vector<ObjTexture> guiobjbg;
// first control texture index of each GUI
std::vector<int> guiobjddbref;
// Overlays textures
std::vector<ObjTexture> overtxs;
// For debugging room masks
RoomAreaMask debugRoomMask = kRoomAreaNone;
ObjTexture debugRoomMaskObj;
int debugMoveListChar = -1;
ObjTexture debugMoveListObj;
ObjTexture cursor_tx;

// TODO: RAII wrapper around IGraphicShader and IShaderInstance,
// should dispose using EngineServices::GfxDriver->DeleteShaderProgram etc.
std::vector<IGraphicShader *> customShaders;
std::vector<IShaderInstance *> shaderInstances;

// Draw cache: keep record of all kinds of things related to the previous drawing state
//
// Cached character and object states, used to determine
// whether these require texture update
std::vector<ObjectCache> charcache;
ObjectCache objcache[MAX_ROOM_OBJECTS];
std::vector<Point> overcache;

// Room background sprite; dispose_room_background_ddb destroys it when the room is unloaded
static IDriverDependantBitmap *roomBackgroundBmp = nullptr;
bool current_background_is_dirty = false;


// Buffer and info flags for viewport/camera pairs rendering;
// Hardware and software modes use different members of this struct
struct RoomCameraDrawData
{
    // TODO: separate camera render target, have 1 per camera, not 1 per view/cam pair
    IDriverDependantBitmap *CamRenderTarget = nullptr;
    IDriverDependantBitmap *ViewRenderTarget = nullptr;

    // Intermediate bitmap for the software drawing method.
    // We use this bitmap in case room camera has scaling enabled, we draw dirty room rects on it,
    // and then pass to software renderer which draws sprite on top and then either blits or stretch-blits
    // to the virtual screen.
    // For more details see comment in ALSoftwareGraphicsDriver::RenderToBackBuffer().
    PBitmap Buffer;           // this is the actual bitmap
    PBitmap Frame;            // this is either same bitmap reference or sub-bitmap of virtual screen
    bool IsOffscreen = false; // whether room viewport was offscreen (cannot use sub-bitmap)
    bool IsOverlap = false;   // whether room viewport overlaps any others (marking dirty rects is complicated)

    ~RoomCameraDrawData();
};

RoomCameraDrawData::~RoomCameraDrawData()
{
    EngineServices &services = EngineServices::Current();
    if (CamRenderTarget)
        services.GfxDriver->DestroyDDB(CamRenderTarget);
    if (ViewRenderTarget)
        services.GfxDriver->DestroyDDB(ViewRenderTarget);
}

std::vector<RoomCameraDrawData> CameraDrawData;


// Describes a texture or node description, for sorting and passing into renderer
struct SpriteListEntry
{
    IDriverDependantBitmap *DDB = nullptr;
    int X = 0;
    int Y = 0;
    int Z = 0;
    Rect AABB;
    // Mark for the render stage callback (if >= 0 other fields are ignored)
    int RenderStage = -1;
    // Optional sprite identifier; used as a second factor when sorting
    uint32_t DrawIndex = 0u;

    SpriteListEntry(IDriverDependantBitmap *ddb, int x, int y, const Rect &aabb)
        : DDB(ddb),
          X(x),
          Y(y),
          Z(0),
          AABB(aabb),
          RenderStage(-1),
          DrawIndex(0u)
    {
    }
    SpriteListEntry(IDriverDependantBitmap *ddb, int x, int y, int z, const Rect &aabb, int render_stage,
                    uint32_t draw_index = 0u)
        : DDB(ddb),
          X(x),
          Y(y),
          Z(z),
          AABB(aabb),
          RenderStage(render_stage),
          DrawIndex(draw_index)
    {
    }
};

// Two lists of sprites to push into renderer during next render pass
// thingsToDrawList - is the main list, unsorted, drawn in the index order
std::vector<SpriteListEntry> thingsToDrawList;
// sprlist - will be sorted using baseline and appended to main list
std::vector<SpriteListEntry> sprlist;

// For raw drawing
std::unique_ptr<Bitmap> raw_saved_screen;


void setpal()
{
    set_palette_range(Game::Current().Palette, 0, 255, 0);
}

Bitmap *CreateCompatBitmap(int width, int height, int col_depth)
{
    return CreateCompatBitmap(Game::Current(), EngineServices::Current(), width, height, col_depth);
}

Bitmap *CreateCompatBitmap(Game &game, EngineServices &services, int width, int height, int col_depth)
{
    return new Bitmap(
        width, height,
        services.GfxDriver->GetCompatibleBitmapFormat(col_depth == 0 ? game.Def().GetColorDepth() : col_depth));
}

// PrepareSpriteForUseImpl converts input bitmap to format which may be used
// in AGS sprite operations, including raw drawing operations.
// In addition, in rare cases, it may require a conversion to a format
// compatible with the graphics driver (which may be converted to a texture).
// * conv_to_gamedepth - tells whether the sprite has to be matching game's
//   default color depth; otherwise its color depth is to be kept (if possible).
// * make_opaque - for sprites with alpha channel (ARGB) tells to make their
//   alpha fully opaque, if that's necessary for the sprite's use.
// * keep_mask - tells whether to keep mask pixels when converting from another
//   color depth. May be useful to disable mask when the source is a 8-bit
//   palette-based image and the opaque sprite is intended.
static Bitmap *PrepareSpriteForUseImpl(Bitmap *bitmap, bool conv_to_gamedepth, bool make_opaque, bool keep_mask,
                                       const RGB *bm_palette)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    // sprite must be converted to game's color depth;
    // this behavior is hardcoded in the current engine version
    const int bmp_col_depth = bitmap->GetColorDepth();
    const int game_col_depth = game.Def().GetColorDepth();

    // Palette must be selected if we convert a 8-bit bitmap for a 32-bit game
    const bool must_switch_palette = conv_to_gamedepth && (bitmap->GetColorDepth() == 8) && (game_col_depth > 8);
    if (must_switch_palette)
        select_palette(bm_palette != nullptr ? bm_palette : game.Palette);

    Bitmap *new_bitmap = bitmap;

    // If it was requested to convert bitmap to the game's default color depth,
    // then do so if bitmap is not matching the game.
    bool was_conv_to_gamedepth = false;
    if (conv_to_gamedepth && (bmp_col_depth != game_col_depth))
    {
        // Prior to downgrading a non-opaque 32-bit sprite,
        // replace its alpha channel to a regular transparency mask.
        if ((bmp_col_depth == 32) && !make_opaque)
        {
            BitmapHelper::ReplaceHalfAlphaWithRGBMask(bitmap);
        }

        new_bitmap =
            GfxUtil::ConvertBitmap(bitmap, services.GfxDriver->GetCompatibleBitmapFormat(game_col_depth), keep_mask);
        was_conv_to_gamedepth = true;
    }

    // Handle alpha channel values for 32-bit bitmaps in 32-bit games.
    // If it was requested to make bitmap opaque, then force all alpha to full.
    // If the bitmap was converted from less depth to 32-bit, then create
    // fully-opaque alpha channel, except for the existing MASK_COLOR pixels.
    // Else, 32-bit bitmaps must have transparent pixels marked as MASK_COLOR.
    // This adjustment is currently required for DrawingSurface operations
    // in script. (TODO: find out if this may be removed at some point)
    if ((game_col_depth == 32) && (new_bitmap->GetColorDepth() == 32))
    {
        if (make_opaque)
            BitmapHelper::MakeOpaque(new_bitmap);
        else if (was_conv_to_gamedepth)
            BitmapHelper::MakeOpaqueSkipMask(new_bitmap);
        else
            BitmapHelper::ReplaceZeroAlphaWithRGBMask(new_bitmap);
    }

    // Finally, if we did not create a new copy already, - ensure gfxdriver compatible format
    if (new_bitmap == bitmap)
        new_bitmap = GfxUtil::ConvertBitmap(
            bitmap, services.GfxDriver->GetCompatibleBitmapFormat(bitmap->GetColorDepth()), keep_mask);

    if (must_switch_palette)
        unselect_palette();

    return new_bitmap;
}

Bitmap *PrepareSpriteForUse(Bitmap *bitmap, bool conv_to_gamedepth, bool make_opaque, bool keep_mask,
                            const RGB *bm_palette)
{
    Bitmap *new_bitmap = PrepareSpriteForUseImpl(bitmap, conv_to_gamedepth, make_opaque, keep_mask, bm_palette);
    if (new_bitmap != bitmap)
        delete bitmap;
    return new_bitmap;
}

PBitmap PrepareSpriteForUse(PBitmap bitmap, bool conv_to_gamedepth, bool make_opaque, bool keep_mask,
                            const RGB *bm_palette)
{
    Bitmap *new_bitmap = PrepareSpriteForUseImpl(bitmap.get(), conv_to_gamedepth, make_opaque, keep_mask, bm_palette);
    return new_bitmap == bitmap.get() ? bitmap : PBitmap(new_bitmap); // if bitmap is same, don't create new smart ptr!
}

Bitmap *CopyScreenIntoBitmap(int width, int height, const Rect *src_rect, bool at_native_res,
                             uint32_t batch_skip_filter)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Bitmap *dst = new Bitmap(width, height, game_def.GetColorDepth());
    GraphicResolution want_fmt;
    // If the size and color depth are supported, then we may copy right into our final bitmap
    if (services.GfxDriver->GetCopyOfScreenIntoBitmap(dst, src_rect, at_native_res, &want_fmt, batch_skip_filter))
        return dst;

    // Otherwise we might need to copy between few bitmaps...
    // Get screenshot in the suitable format
    std::unique_ptr<Bitmap> buf_screenfmt(new Bitmap(want_fmt.Width, want_fmt.Height, want_fmt.ColorDepth));
    services.GfxDriver->GetCopyOfScreenIntoBitmap(buf_screenfmt.get(), src_rect, at_native_res, nullptr,
                                                  batch_skip_filter);
    // If color depth does not match, and we must stretch-blit, then we need another helper bmp,
    // because Allegro does not support stretching with mismatching color depths
    std::unique_ptr<Bitmap> buf_fixdepth;
    Bitmap *blit_from = buf_screenfmt.get();
    if ((dst->GetSize() != blit_from->GetSize()) && (want_fmt.ColorDepth != game_def.GetColorDepth()))
    {
        buf_fixdepth = std::make_unique<Bitmap>(want_fmt.Width, want_fmt.Height, game_def.GetColorDepth());
        buf_fixdepth->Blit(buf_screenfmt.get());
        blit_from = buf_fixdepth.get();
    }

    // Now either blit or stretch-blit
    if (dst->GetSize() == blit_from->GetSize())
    {
        dst->Blit(blit_from);
    }
    else
    {
        dst->StretchBlt(blit_from, RectWH(dst->GetSize()));
    }
    return dst;
}

void create_blank_image(int coldepth)
{
    EngineServices &services = EngineServices::Current();
    std::unique_ptr<Bitmap> blank(CreateCompatBitmap(16, 16, coldepth));
    blank->Clear();
    blankImage = services.GfxDriver->CreateDDBFromBitmap(blank.get(), kTxFlags_Opaque);
    blankSidebarImage = services.GfxDriver->CreateDDBFromBitmap(blank.get(), kTxFlags_Opaque);
}

void destroy_blank_image()
{
    EngineServices &services = EngineServices::Current();
    if (blankImage)
        services.GfxDriver->DestroyDDB(blankImage);
    if (blankSidebarImage)
        services.GfxDriver->DestroyDDB(blankSidebarImage);
    blankImage = nullptr;
    blankSidebarImage = nullptr;
}

int MakeColor(int color_index)
{
    return BitmapHelper::AGSColorToBitmapColor(color_index, Game::Current().Def().GetColorDepth());
}

void init_draw_method()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    dispose_draw_method(); // ensure that previous draw resources are disposed

    drawstate.SoftwareRender = !services.GfxDriver->HasAcceleratedTransform();
    drawstate.FullFrameRedraw = services.GfxDriver->RequiresFullRedrawEachFrame();
    GUI::Context.SoftwareRender = drawstate.SoftwareRender;

    // Must init this as early as possible, as this affects bitmap->texture conv
    services.GfxDriver->UseSmoothScaling(game.Play.ShouldAASprites());

    if (drawstate.SoftwareRender)
    {
        drawstate.WalkBehindMethod = DrawOverCharSprite;
    }
    else
    {
        drawstate.WalkBehindMethod = DrawAsSeparateSprite;
        create_blank_image(game.Def().GetColorDepth());
        size_t tx_cache_size = services.Config.TextureCacheSize * 1024;
        // If graphics driver can report available texture memory,
        // then limit the setting by, let's say, 66% of it (we use it for other things)
        uint64_t avail_tx_mem = services.GfxDriver->GetAvailableTextureMemory();
        if (avail_tx_mem > 0)
            tx_cache_size = std::min<size_t>(SIZE_MAX, std::min<uint64_t>(tx_cache_size, avail_tx_mem * 0.66));
        texturecache.SetMaxCacheSize(tx_cache_size);
        Debug::Printf("Texture cache set: %zu KB", tx_cache_size / 1024);
    }

    on_mainviewport_changed();
    init_room_drawdata();
    if (services.GfxDriver->UsesMemoryBackBuffer())
        services.GfxDriver->GetMemoryBackBuffer()->Clear();

    // Allocate a single shader and shader instance slot for default "null" shader
    add_custom_shader(nullptr, 0u);
    add_shader_instance(nullptr, 0u);
}

void dispose_draw_method()
{
    dispose_room_drawdata();
    dispose_invalid_regions(false);
    destroy_blank_image();
    dispose_all_custom_shaders();
}

static void alloc_fixed_drawindexes()
{
    uint32_t draw_index = 1u; // DrawIndex 0 is reserved for walk-behinds
    for (auto &actsp : actsps)
        actsp.DrawIndex = draw_index++;
    for (auto &guidraw : guibg)
        guidraw.DrawIndex = draw_index++;
    drawstate.FixedDrawIndexBase = draw_index;
    drawstate.NextDrawIndex = draw_index;
}

void init_game_drawdata()
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    // character and object caches
    charcache.resize(game_def.CharacterCount);
    for (size_t i = 0; i < (size_t)MAX_ROOM_OBJECTS; ++i)
        objcache[i] = ObjectCache();
#if (AGS_PLATFORM_DEBUG)
    for (auto &ch : game.Characters)
        charcache[ch.ID].tag.Format("CHAR%d:%s", ch.ID, ch.ScriptName.GetCStr());
#endif

    size_t actsps_num = game_def.CharacterCount + MAX_ROOM_OBJECTS;
    actsps.resize(actsps_num);

    guihelpbg.resize(game_def.GuiCount);
    guibg.resize(game_def.GuiCount);
    gui_render_tex.resize(game_def.GuiCount);
    int guio_num = 0;
    // Prepare GUI cache lists and build the quick reference for controls cache
    guiobjddbref.resize(game_def.GuiCount);
    for (const auto &gui : game.Guis)
    {
        guiobjddbref[gui.GetID()] = guio_num;
        guio_num += gui.GetControlCount();
    }
    guiobjbg.resize(guio_num);
    alloc_fixed_drawindexes();
}

void dispose_engine_overlay();

void dispose_game_drawdata()
{
    clear_drawobj_cache(false /* reset everything */);

    charcache.clear();
    actsps.clear();
    walkbehindobj.clear();
    guihelpbg.clear();
    texturecache_clear();
    guibg.clear();
    gui_render_tex.clear();
    guiobjbg.clear();
    guiobjddbref.clear();

    dispose_engine_overlay();
}

static void dispose_debug_room_drawdata()
{
    debugRoomMaskObj = ObjTexture();
    debugMoveListObj = ObjTexture();
}

void dispose_room_drawdata()
{
    CameraDrawData.clear();
    dispose_invalid_regions(true);
}

void dispose_room_background_ddb()
{
    if (roomBackgroundBmp != nullptr)
    {
        EngineServices::Current().GfxDriver->DestroyDDB(roomBackgroundBmp);
        roomBackgroundBmp = nullptr;
    }
}

void clear_drawobj_cache(bool keep_sprite_callbacks)
{
    EngineServices &services = EngineServices::Current();
    // clear the character cache
    for (auto &cc : charcache)
    {
        cc = ObjectCache();
    }
    // clear the object cache
    for (int i = 0; i < MAX_ROOM_OBJECTS; ++i)
    {
        objcache[i] = ObjectCache();
    }
    // room overlays cache
    overcache.clear();

    // cleanup Character + Room object textures
    for (auto &o : actsps)
        o = ObjTexture();
    for (auto &o : walkbehindobj)
        o = ObjTexture();
    // cleanup GUI and controls textures
    for (auto &o : guibg)
        o = ObjTexture();
    for (auto &tex : gui_render_tex)
    {
        if (tex)
            services.GfxDriver->DestroyDDB(tex);
        tex = nullptr;
    }
    for (auto &o : guiobjbg)
        o = ObjTexture();
    for (auto &hbg : guihelpbg)
        hbg.reset();
    overtxs.clear();
    // Mouse cursor texture
    cursor_tx = ObjTexture();

    // Clear sprite update notification blocks
    if (keep_sprite_callbacks)
    {
        std::unordered_map<sprkey_t, SpriteNotifyControl> clean_map;
        for (const auto &n : drawstate.SpriteNotifyMap)
        {
            if (n.second.SpriteUpdated)
                clean_map.insert(n);
        }
        drawstate.SpriteNotifyMap = std::move(clean_map);
    }
    else
    {
        drawstate.SpriteNotifyMap.clear();
    }

    dispose_debug_room_drawdata();
}

void release_drawobj_rendertargets()
{
    EngineServices &services = EngineServices::Current();
    if (!services.GfxDriver->ShouldReleaseRenderTargets())
        return;

    services.GfxDriver->ClearDrawLists(); // force clear to ensure nothing stays cached
    for (auto &camdata : CameraDrawData)
    {
        if (camdata.CamRenderTarget)
            services.GfxDriver->DestroyDDB(camdata.CamRenderTarget);
        camdata.CamRenderTarget = nullptr;
        if (camdata.ViewRenderTarget)
            services.GfxDriver->DestroyDDB(camdata.ViewRenderTarget);
        camdata.ViewRenderTarget = nullptr;
    }
    for (auto &tex : gui_render_tex)
    {
        if (tex)
            services.GfxDriver->DestroyDDB(tex);
        tex = nullptr;
    }
}

void on_mainviewport_changed()
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (!drawstate.FullFrameRedraw)
    {
        const auto &view = game.Viewports.GetMainViewport();
        set_invalidrects_globaloffs(view.Left, view.Top);
        // the black background region covers whole game screen
        init_invalid_regions(-1, game_def.GetGameRes(), RectWH(game_def.GetGameRes()));
        if (game_def.GetGameRes().ExceedsByAny(view.GetSize()))
            clear_letterbox_borders();
    }
}

// Allocates a bitmap for rendering camera/viewport pair (software render mode)
void prepare_roomview_frame(Viewport *view)
{
    Room &room = Room::Current();
    if (!view->GetCamera())
        return; // no camera link
    const int view_index = view->GetID();
    const Size view_sz = view->GetRect().GetSize();
    const Size cam_sz = view->GetCamera()->GetRect().GetSize();
    const bool has_rotation = view->GetCamera()->GetRotation() != 0.f;
    RoomCameraDrawData &draw_dat = CameraDrawData[view_index];
    // We use intermediate bitmap to render camera/viewport pair in software mode under these conditions:
    // * camera size and viewport size are different (this may be suboptimal to paint dirty rects stretched,
    //   and also Allegro backend cannot stretch background of different color depth).
    // * viewport is located outside of the virtual screen (even if partially): subbitmaps cannot contain
    //   regions outside of master bitmap, and we must not clamp surface size to virtual screen because
    //   plugins may want to also use viewport bitmap, therefore it should retain full size.
    if (cam_sz == view_sz && !draw_dat.IsOffscreen && !has_rotation)
    { // note we keep the buffer allocated in case it will become useful later
        draw_dat.Frame.reset();
    }
    else
    {
        PBitmap &camera_frame = draw_dat.Frame;
        PBitmap &camera_buffer = draw_dat.Buffer;
        if (!camera_buffer || camera_buffer->GetWidth() < cam_sz.Width || camera_buffer->GetHeight() < cam_sz.Height)
        {
            // Allocate new buffer bitmap with an extra size in case they will want to zoom out
            Size alloc_sz = Size::Clamp(cam_sz * 2, Size(1, 1), Size(room.Width, room.Height));
            camera_buffer.reset(
                new Bitmap(alloc_sz.Width, alloc_sz.Height,
                           EngineServices::Current().GfxDriver->GetMemoryBackBuffer()->GetColorDepth()));
        }

        if (!camera_frame || camera_frame->GetSize() != cam_sz)
        {
            camera_frame.reset(BitmapHelper::CreateSubBitmap(camera_buffer.get(), RectWH(cam_sz)));
        }
    }
}

// Syncs room viewport and camera in case either size has changed
void sync_roomview(Viewport *view)
{
    if (view->GetCamera() == nullptr)
        return;
    // Note the dirty regions' viewport is found using absolute offset on game screen
    init_invalid_regions(view->GetID(), view->GetCamera()->GetRect().GetSize(),
                         Game::Current().Viewports.GetRoomViewportAbs(view->GetID()));
    prepare_roomview_frame(view);
}

void init_room_drawdata()
{
    Game &game = Game::Current();
    if (game.DisplayedRoom < 0)
        return; // not loaded yet

    // Must realloc, because the ObjTextures are cleared on room change
    alloc_fixed_drawindexes();

    if (drawstate.WalkBehindMethod == DrawAsSeparateSprite)
    {
        walkbehinds_generate_sprites();
    }

    // Update debug overlays, if any were on
    debug_draw_room_mask(debugRoomMask);
    debug_draw_movelist(debugMoveListChar);

    const int view_count = game.Viewports.GetRoomViewportCount();
    CameraDrawData.resize(view_count);
    if (!drawstate.FullFrameRedraw)
    {
        // Make sure camera frame buffers are created for software drawing
        for (int i = 0; i < view_count; ++i)
            sync_roomview(game.Viewports.GetRoomViewport(i).get());

#if (AGS_PLATFORM_DEBUG)
        for (size_t i = 0; i < Room::Current().State->Objects.size(); ++i)
            objcache[i].tag.Format("OBJ%d:%s", (int)i, Room::Current().Objects[i].ScriptName.GetCStr());
#endif
    }
}

void on_roomviewport_created(int index)
{
    if (Game::Current().DisplayedRoom < 0)
        return;
    if ((size_t)index < CameraDrawData.size())
        return;
    CameraDrawData.resize(index + 1);
}

void on_roomviewport_deleted(int index)
{
    if (Game::Current().DisplayedRoom < 0)
        return;
    CameraDrawData.erase(CameraDrawData.begin() + index);
    if (!drawstate.FullFrameRedraw)
        delete_invalid_regions(index);
}

void on_roomviewport_changed(Viewport *view)
{
    EngineServices &services = EngineServices::Current();
    // Following update is only interesting for the software renderer
    if (drawstate.FullFrameRedraw || (Game::Current().DisplayedRoom < 0))
        return;
    if (!view->IsVisible() || view->GetCamera() == nullptr)
        return;
    CameraDrawData[view->GetID()].IsOffscreen =
        !IsRectInsideRect(RectWH(services.GfxDriver->GetMemoryBackBuffer()->GetSize()), view->GetRect());
    // Always resync, because dirty rects store viewport's screen position too:
    // if left stale, they will blit the room onto the old position when drawing
    // directly to the screen, and may write past the backbuffer's bounds.
    sync_roomview(view);
    // TODO: don't have to do this all the time, perhaps do "dirty rect" method
    // and only clear previous viewport location?
    invalidate_screen();
    services.GfxDriver->GetMemoryBackBuffer()->Clear();
}

void detect_roomviewport_overlaps(size_t z_index)
{
    Game &game = Game::Current();
    // Following update is only interesting for the software renderer
    if (drawstate.FullFrameRedraw || (game.DisplayedRoom < 0))
        return;
    // Find out if we overlap or are overlapped by anything;
    const auto &viewports = game.Viewports.GetRoomViewportsZOrdered();
    for (; z_index < viewports.size(); ++z_index)
    {
        auto this_view = viewports[z_index];
        const int this_id = this_view->GetID();
        bool is_overlap = false;
        if (!this_view->IsVisible())
            continue;
        for (size_t z_index2 = 0; z_index2 < z_index; ++z_index2)
        {
            if (!viewports[z_index2]->IsVisible())
                continue;
            if (AreRectsIntersecting(this_view->GetRect(), viewports[z_index2]->GetRect()))
            {
                is_overlap = true;
                break;
            }
        }
        if (CameraDrawData[this_id].IsOverlap != is_overlap)
        {
            CameraDrawData[this_id].IsOverlap = is_overlap;
            prepare_roomview_frame(this_view.get());
        }
    }
}

void on_roomcamera_changed(Camera *cam)
{
    // Following update is only interesting for the software renderer
    if (drawstate.FullFrameRedraw || (Game::Current().DisplayedRoom < 0))
        return;
    if (cam->HasChangedSize())
    {
        auto viewrefs = cam->GetLinkedViewports();
        for (auto vr : viewrefs)
        {
            PViewport vp = vr.lock();
            if (vp)
                sync_roomview(vp.get());
        }
    }
    // TODO: only invalidate what this particular camera sees
    invalidate_screen();
}

void mark_object_changed(int obj_id)
{
    objcache[obj_id].y = -9999;
}

void reset_drawobj_dynamic_index()
{
    drawstate.NextDrawIndex = drawstate.FixedDrawIndexBase;
}

void add_drawobj_for_overlay(int objnum)
{
    if (objnum > 0)
    {
        if (static_cast<uint32_t>(objnum) >= overtxs.size())
        {
            overtxs.resize(static_cast<uint32_t>(objnum) + 1);
            if (drawstate.SoftwareRender)
                overcache.resize(static_cast<uint32_t>(objnum) + 1, Point(INT32_MIN, INT32_MIN));
        }

        overtxs[objnum].DrawIndex = drawstate.NextDrawIndex;
        drawstate.NextDrawIndex =
            (drawstate.NextDrawIndex == UINT32_MAX) ? drawstate.FixedDrawIndexBase : drawstate.NextDrawIndex + 1;
    }
}

void reset_drawobj_for_overlay(int objnum)
{
    if (objnum > 0 && static_cast<size_t>(objnum) < overtxs.size())
    {
        overtxs[objnum] = ObjTexture();
        if (drawstate.SoftwareRender)
            overcache[objnum] = Point(INT32_MIN, INT32_MIN);
    }
}

uint32_t add_sprite_changed_callback(int sprnum, ISpriteUser *user)
{
    // don't register this callback if sprite does not exist, or if it's not dynamic
    if (!EngineServices::Current().Sprites.DoesSpriteExist(sprnum) ||
        !Game::Current().SpriteInfos[sprnum].IsDynamicSprite())
        return 0u;

    SpriteNotifyControl *notify_ctrl;
    auto it_notify = drawstate.SpriteNotifyMap.find(sprnum);
    if (it_notify != drawstate.SpriteNotifyMap.end())
        notify_ctrl = &it_notify->second;
    else
        notify_ctrl = &drawstate.SpriteNotifyMap.insert(std::make_pair(sprnum, sprnum)).first->second;
    return notify_ctrl->SpriteUpdated.Add(user, &ISpriteUser::OnSpriteUpdate);
}

void remove_sprite_changed_callback(int sprnum, ISpriteUser *user)
{
    // don't register this callback if sprite does not exist, or if it's not dynamic
    if (!EngineServices::Current().Sprites.DoesSpriteExist(sprnum) ||
        !Game::Current().SpriteInfos[sprnum].IsDynamicSprite())
        return;

    auto it_notify = drawstate.SpriteNotifyMap.find(sprnum);
    if (it_notify != drawstate.SpriteNotifyMap.end())
    {
        it_notify->second.SpriteUpdated.Remove(user);
    }
}

void replace_sprite_changed_callback(int old_sprnum, int new_sprnum, ISpriteUser *user)
{
    // NOTE: keep in mind that, because of how dynamic sprites are referenced in script,
    // new dynamic sprites may accidentally get same IDs as previously deleted ones,
    // so we cannot tell that if sprite numbers are equal then it's the same sprite.
    if ((old_sprnum != new_sprnum) && (old_sprnum > 0))
    {
        remove_sprite_changed_callback(old_sprnum, user);
    }

    // NOTE: add_sprite_changed_callback will not add the same callback twice, so it's safe to call always
    if ((new_sprnum > 0) && EngineServices::Current().Sprites.DoesSpriteExist(new_sprnum) &&
        Game::Current().SpriteInfos[new_sprnum].IsDynamicSprite())
    {
        add_sprite_changed_callback(new_sprnum, user);
    }
}

void notify_sprite_changed(int sprnum, bool deleted)
{
    // a game aside draws nothing: the textures and the callbacks of this number are the running game's
    if (Game::IsCurrentAside())
        return;
    assert(sprnum >= 0 && static_cast<uint32_t>(sprnum) < Game::Current().SpriteInfos.size());
    // Update texture cache (regen texture or clear from cache)
    if (deleted)
        clear_shared_texture(sprnum);
    else
        update_shared_texture(sprnum);

    // For texture-based renderers updating a shared texture will already
    // update all the related drawn objects on screen. But there are still
    // few cases where that won't be enough:
    // 1. Software renderer, currently does not use shared texture objects,
    // so won't be able to detect that anything have changed.
    // (This maybe can be resolved, syncing how software mode DDBs work with
    // real texture-based ones)
    // 2. There are still objects, such as GUIs and GUI controls, which
    // do not pass sprites directly to the renderer, but blit them onto the
    // intermediate images first. For these we need a direct notification
    // mechanism, via callbacks, that would let them mark themselves as
    // modified. E.g. inventory windows would need to be redrawn whenever
    // a dynamic sprite assigned as a inventory item's graphic was edited.
    // 3. Following notification mechanism also makes it simpler to
    // notify texture-based renderers in a specific case when a deleted
    // sprite was replaced by another of same ID.
    {
        auto it_notify = drawstate.SpriteNotifyMap.find(sprnum);
        if (it_notify != drawstate.SpriteNotifyMap.end())
        {
            if (it_notify->second.NotifyMark)
                *it_notify->second.NotifyMark = UINT32_MAX; // set notification mark
            it_notify->second.NotifyMark.reset();           // detach the notification mark
            it_notify->second.SpriteUpdated(sprnum);        // run callback

            // NOTE: only erase the notification object here if there are no registered
            // callbacks left. Unfortunately, the mechanics of dynamic sprites in the
            // engine are such that if a old sprite got deleted and a new one created
            // immediately after, then there's a chance that it will get same ID.
            // Many games have a oversight where they do not reassign a new sprite
            // to an object, but it gets "hooked up" having accidentally same ID.
            if (deleted && !it_notify->second.SpriteUpdated)
                drawstate.SpriteNotifyMap.erase(it_notify); // remove the control entry
        }
    }
}

void texturecache_get_state(size_t &max_size, size_t &cur_size, size_t &locked_size, size_t &ext_size)
{
    max_size = texturecache.GetMaxCacheSize();
    cur_size = texturecache.GetCacheSize();
    locked_size = texturecache.GetLockedSize();
    ext_size = texturecache.GetExternalSize();
}

size_t texturecache_get_size()
{
    return texturecache.GetCacheSize();
}

void texturecache_clear()
{
    texturecache.Clear();
}

// The graphics driver made its device again (Ali3DDeviceResetException): every texture is empty. What holds one is
// dropped, as a restore does, and made again from its bitmap when the frame is made again (render_graphics); a
// shader's extra textures are looked up again from their sprites.
static void DropTexturesAfterDeviceReset()
{
    clear_drawobj_cache(true /* keep object callbacks */);
    texturecache.DetachAll();
    RestoreShaderTextures();
    // What a frame makes again only when it is marked changed (a restore marks it with the room's load): the
    // background and the walk-behinds, the GUIs and their controls, the overlays, the cursor
    mark_current_background_dirty();
    GUIE::MarkAllGUIForUpdate(true, false);
    auto &overs = get_overlays();
    for (size_t i = 0; i < overs.size(); ++i)
    {
        if (!overs.IsFree(i))
            overs[i].MarkChanged();
    }
    Game::Current().Cursor.GState.MarkChanged();
}

void update_shared_texture(uint32_t sprite_id)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    auto txdata = texturecache.Get(sprite_id);
    if (!txdata)
        return;

    const auto &res = txdata->Res;
    if (res.Width == game.SpriteInfos[sprite_id].Width && res.Height == game.SpriteInfos[sprite_id].Height)
    {
        services.GfxDriver->UpdateTexture(txdata.get(), services.Sprites[sprite_id], false);
    }
    else
    {
        // Remove texture from cache, assume it will be recreated on demand
        texturecache.Dispose(sprite_id);
    }
}

void clear_shared_texture(uint32_t sprite_id)
{
    texturecache.Dispose(sprite_id);
}

std::shared_ptr<Texture> texturecache_precache(uint32_t sprite_id)
{
    return texturecache.GetOrLoad(sprite_id, nullptr, false);
}

void add_custom_shader(IGraphicShader *shader, uint32_t at_index)
{
    if (customShaders.size() <= at_index)
    {
        customShaders.resize(at_index + 1);
    }
    else if (customShaders[at_index] != nullptr)
    {
        delete_custom_shader(at_index);
    }

    customShaders[at_index] = shader;
}

IGraphicShader *get_custom_shader(uint32_t sh_index)
{
    if (sh_index >= customShaders.size())
        return nullptr;
    return customShaders[sh_index];
}

void delete_custom_shader(uint32_t shader_id)
{
    // the driver's shaders are made for the running game alone (RestoreShaders): a game aside's number is not theirs
    if (Game::IsCurrentAside())
        return;
    if (shader_id < customShaders.size() && customShaders[shader_id] != nullptr)
    {
        EngineServices::Current().GfxDriver->DeleteShaderProgram(customShaders[shader_id]);
        customShaders[shader_id] = {};
    }
}

void add_shader_instance(Engine::IShaderInstance *shader_instance, uint32_t at_index)
{
    if (shaderInstances.size() <= at_index)
    {
        shaderInstances.resize(at_index + 1);
    }
    else if (shaderInstances[at_index] != nullptr)
    {
        delete_shader_instance(at_index);
    }

    shaderInstances[at_index] = shader_instance;
}

IShaderInstance *get_shader_instance(uint32_t shinst_index)
{
    if (shinst_index >= shaderInstances.size())
        return nullptr;
    return shaderInstances[shinst_index];
}

void delete_shader_instance(uint32_t shader_inst_id)
{
    // as delete_custom_shader: a game aside's instance has no driver's instance
    if (Game::IsCurrentAside())
        return;
    if (shader_inst_id < shaderInstances.size() && shaderInstances[shader_inst_id] != nullptr)
    {
        EngineServices::Current().GfxDriver->DeleteShaderInstance(shaderInstances[shader_inst_id]);
        shaderInstances[shader_inst_id] = {};
    }
}

void dispose_all_custom_shaders()
{
    EngineServices &services = EngineServices::Current();
    for (auto &shinst : shaderInstances)
    {
        if (shinst)
            services.GfxDriver->DeleteShaderInstance(shinst);
    }
    shaderInstances.clear();
    for (auto &sh : customShaders)
    {
        if (sh)
            services.GfxDriver->DeleteShaderProgram(sh);
    }
    customShaders.clear();
}

static void update_global_shader_constants()
{
    GlobalShaderConstants constants;
    auto now = Clock::now();
    // TODO: perhaps count time since engine launched?
    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    constants.Time = static_cast<float>(now_ms) / 1000.f;
    constants.GameFrame = get_loop_counter();
    EngineServices::Current().GfxDriver->SetGlobalShaderConstants(constants);
}

Bitmap *initialize_sprite(sprkey_t index, Bitmap *image, uint32_t &sprite_flags)
{
    return PrepareSpriteForUse(image, (sprite_flags & SPF_KEEPDEPTH) == 0);
}

void post_init_sprite(sprkey_t index)
{
    pl_run_plugin_hooks(kPluginEvt_SpriteLoad, index);
}

void invalidate_screen()
{
    invalidate_all_rects();
}

void invalidate_rect(int x1, int y1, int x2, int y2, bool in_room)
{
    invalidate_rect_ds(x1, y1, x2, y2, in_room);
}

void invalidate_sprite(int x1, int y1, IDriverDependantBitmap *pic, bool in_room)
{
    invalidate_rect_ds(x1, y1, x1 + pic->GetWidth(), y1 + pic->GetHeight(), in_room);
}

void invalidate_sprite_glob(int x1, int y1, IDriverDependantBitmap *pic)
{
    invalidate_rect_global(x1, y1, x1 + pic->GetWidth(), y1 + pic->GetHeight());
}

void mark_current_background_dirty()
{
    current_background_is_dirty = true;
}


void draw_and_invalidate_text(Bitmap *ds, int x1, int y1, int font, color_t text_color, const char *text)
{
    wouttext_outline(ds, x1, y1, font, text_color, text);
    invalidate_rect(x1, y1, x1 + get_text_width_outlined(text, font), y1 + get_font_height_outlined(font) + 1, false);
}

// Renders black borders for the legacy boxed game mode,
// where whole game screen changes size between large and small rooms
static void render_black_borders()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const Rect &viewport = game.Viewports.GetMainViewport();
    if (viewport.Top > 0)
    {
        // letterbox borders
        blankImage->SetStretch(game.Def().GetGameRes().Width, viewport.Top, false);
        services.GfxDriver->DrawSprite(0, 0, blankImage);
        services.GfxDriver->DrawSprite(0, viewport.Bottom + 1, blankImage);
    }
    if (viewport.Left > 0)
    {
        // sidebar borders for widescreen
        blankSidebarImage->SetStretch(viewport.Left, viewport.GetHeight(), false);
        services.GfxDriver->DrawSprite(0, 0, blankSidebarImage);
        services.GfxDriver->DrawSprite(viewport.Right + 1, 0, blankSidebarImage);
    }
}


bool render_to_screen()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    // Stage: final plugin callback (still drawn on game screen)
    if (pl_any_want_hook(kPluginEvt_FinalScreenDraw))
    {
        services.GfxDriver->BeginSpriteBatch(game.Viewports.GetMainViewport(),
                                             game.Viewports.GetGlobalTransform(drawstate.FullFrameRedraw),
                                             (GraphicFlip)game.Play.ScreenFlip);
        services.GfxDriver->AddRenderEvent(kPluginEvt_FinalScreenDraw, 0);
        services.GfxDriver->EndSpriteBatch();
    }
    // Stage: engine overlay
    construct_engine_overlay();

    // Try set new vsync value, and remember the actual result
    if (isTimerFpsMaxed())
    {
        services.GfxDriver->SetVsync(false);
    }
    else
    {
        bool new_vsync = services.GfxDriver->SetVsync(game.ScSystem.vsync > 0);
        if (new_vsync != (game.ScSystem.vsync != 0))
            System_SetVSyncInternal(new_vsync);
    }

    // Set global constants for any shaders to use
    update_global_shader_constants();

    bool succeeded = false;
    bool device_reset = false;
    while (!succeeded && !services.WantExit && !services.AbortEngine)
    {
        try
        {
            if (drawstate.FullFrameRedraw)
            {
                services.GfxDriver->Render();
            }
            else
            {
                // NOTE: the shake yoff and global flip here will only be used by a software renderer;
                // as hw renderers have these as transform parameters for the parent scene nodes.
                // This may be a matter for the future code improvement.
                //
                // For software renderer, need to blacken upper part of the game frame when shaking screen moves image down
                if (game.Play.ShakeScreenOffsetY > 0)
                {
                    const Rect &viewport = game.Viewports.GetMainViewport();
                    services.GfxDriver->ClearRectangle(viewport.Left, viewport.Top, viewport.GetWidth() - 1,
                                                       game.Play.ShakeScreenOffsetY, nullptr);
                }
                services.GfxDriver->Render(0, game.Play.ShakeScreenOffsetY, (GraphicFlip)game.Play.ScreenFlip);
            }
            succeeded = true;
        }
        catch (Ali3DDeviceResetException &e)
        {
            // The frame was not drawn: render_graphics makes it again, with new textures
            Debug::Printf(kDbgMsg_Warn, "Renderer exception: %s", e.Message.GetCStr());
            DropTexturesAfterDeviceReset();
            device_reset = true;
            succeeded = true;
        }
        catch (Ali3DFullscreenLostException &e)
        {
            Debug::Printf("Renderer exception: %s", e.Message.GetCStr());
            do
            {
                sys_evt_process_pending();
                services.Platform->Delay(300);
            } while (services.GameUpdateSuspend && (!services.WantExit) && (!services.AbortEngine));
        }
    }
    return !device_reset;
}

// Blanks out borders around main viewport in case it became smaller (e.g. after loading another room)
void clear_letterbox_borders()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    const Rect &viewport = game.Viewports.GetMainViewport();
    services.GfxDriver->ClearRectangle(0, 0, game_def.GetGameRes().Width - 1, viewport.Top - 1, nullptr);
    services.GfxDriver->ClearRectangle(0, viewport.Bottom + 1, game_def.GetGameRes().Width - 1,
                                       game_def.GetGameRes().Height - 1, nullptr);
}

void draw_sprite_support_alpha(Bitmap *ds, int xpos, int ypos, Bitmap *image, BlendMode blend_mode, int alpha)
{
    if (alpha <= 0)
        return;

    GfxUtil::DrawSpriteBlend(ds, Point(xpos, ypos), image, blend_mode, alpha);
}

void draw_sprite_slot_support_alpha(Bitmap *ds, int xpos, int ypos, int src_slot, BlendMode blend_mode, int alpha)
{
    draw_sprite_support_alpha(ds, xpos, ypos, EngineServices::Current().Sprites[src_slot], blend_mode, alpha);
}

IDriverDependantBitmap *recycle_ddb_bitmap(IDriverDependantBitmap *ddb, Common::Bitmap *source, bool opaque)
{
    EngineServices &services = EngineServices::Current();
    const int txflags = opaque * kTxFlags_Opaque;

    assert(source);
    if (ddb &&                               // already has an allocated DDB,
        (drawstate.SoftwareRender ||         // is software renderer, or...
         ((ddb->GetRefID() == UINT32_MAX) && // the texture is *not identified*, and...
          (ddb->MatchesFormat(source)))))    // existing DDB format matches
        services.GfxDriver->UpdateDDBFromBitmap(ddb, source);
    else if (ddb) // if existing texture format does not match, then create a new texture
        ddb->AttachData(std::shared_ptr<Texture>(services.GfxDriver->CreateTexture(source, txflags)), txflags);
    else // ...else allocated new DDB
        ddb = services.GfxDriver->CreateDDBFromBitmap(source, txflags);
    return ddb;
}

IDriverDependantBitmap *recycle_ddb_sprite(IDriverDependantBitmap *ddb, uint32_t sprite_id, Common::Bitmap *source,
                                           bool opaque)
{
    EngineServices &services = EngineServices::Current();
    // If sprite_id is not cachable, then fallback to a simpler variant
    if (drawstate.SoftwareRender || sprite_id == UINT32_MAX)
    {
        if (!source && (sprite_id < UINT32_MAX))
            source = services.Sprites[sprite_id];
        return recycle_ddb_bitmap(ddb, source, opaque);
    }

    if (ddb && ddb->IsValid() && ddb->GetRefID() == sprite_id)
        return ddb; // texture in sync

    auto txdata = texturecache.GetOrLoad(sprite_id, source, opaque);
    if (!txdata)
    {
        // On failure - invalidate ddb (we don't want to draw old pixels);
        // or create a dummy one in case it did not exist
        if (ddb)
            ddb->DetachData();
        else
            ddb = services.GfxDriver->CreateDDB();
        return ddb;
    }

    const int txflags = kTxFlags_Opaque * opaque;
    if (ddb)
        ddb->AttachData(txdata, txflags);
    else
        ddb = services.GfxDriver->CreateDDB(txdata, txflags);
    return ddb;
}

IDriverDependantBitmap *recycle_render_target(EngineServices &services, IDriverDependantBitmap *ddb, int width,
                                              int height, int col_depth, bool opaque)
{
    if (ddb && (ddb->GetWidth() == width) && (ddb->GetHeight() == height))
        return ddb;
    if (ddb)
        services.GfxDriver->DestroyDDB(ddb);
    return services.GfxDriver->CreateRenderTargetDDB(width, height, col_depth,
                                                     opaque ? kTxFlags_Opaque : kTxFlags_None);
}

// FIXME: make opaque a property of ObjTexture?!
static void sync_object_texture(ObjTexture &obj, bool opaque = false)
{
    obj.Ddb = recycle_ddb_sprite(obj.Ddb, obj.SpriteID, obj.Bmp.get(), opaque);

    // Handle notification control block for the dynamic sprites
    if ((obj.SpriteID != UINT32_MAX) && Game::Current().SpriteInfos[obj.SpriteID].IsDynamicSprite())
    {
        // For dynamic sprite: check and update a notification block for this drawable
        if (!obj.SpriteNotify || (*obj.SpriteNotify != obj.SpriteID))
        {
            auto it_notify = drawstate.SpriteNotifyMap.find(obj.SpriteID);
            if (it_notify == drawstate.SpriteNotifyMap.end())
            { // if control entry does not exist, then create and share one
                obj.SpriteNotify = std::make_shared<uint32_t>(obj.SpriteID);
                drawstate.SpriteNotifyMap.insert(std::make_pair(obj.SpriteID, obj.SpriteNotify));
            }
            else if (!it_notify->second.NotifyMark)
            { // if control entry exists, but mark is not allocated, then create one
                it_notify->second.NotifyMark = std::make_shared<uint32_t>(obj.SpriteID);
                obj.SpriteNotify = it_notify->second.NotifyMark;
            }
            else
            { // if control entry exists and mark allocated, then use one
                obj.SpriteNotify = it_notify->second.NotifyMark;
            }
        }
    }
    else
    {
        obj.SpriteNotify = nullptr; // reset, for static sprite or without ID
    }
}

//------------------------------------------------------------------------
// Functions for filling the lists of sprites to render
static void clear_draw_list()
{
    thingsToDrawList.clear();
}

static void add_thing_to_draw(IDriverDependantBitmap *ddb, int x, int y)
{
    assert(ddb);
    thingsToDrawList.push_back(SpriteListEntry(ddb, x, y, RectWH(x, y, ddb->GetWidth(), ddb->GetHeight())));
}

static void add_render_stage(int stage)
{
    thingsToDrawList.push_back(SpriteListEntry(nullptr, 0, 0, 0, Rect(), stage));
}

static void clear_sprite_list()
{
    sprlist.clear();
}

// Adds DDB to the sprlist, accepts origin's position x,y (sprite's alignment
// may be found by reading DDB's GetOrigin()), and final AABB in absolute coordinates
// (latter is required for the software renderer).
static void add_to_sprite_list(IDriverDependantBitmap *ddb, int x, int y, const Rect &aabb, int zorder,
                               uint32_t id = 0u)
{
    assert(ddb);
    // completely invisible, so don't draw it at all
    if (ddb->GetAlpha() == 0)
        return;

    sprlist.push_back(SpriteListEntry(ddb, x, y, zorder, aabb, -1, id));
}

// The box in which the software renderer draws an entity's image of image_size: an image turned about its
// centre where the hardware renderers put that centre (GraphicSpace::TurnedImagePos); any other image, and
// every image on the hardware renderers, at the corner of the AABB.
static Rect SpriteDrawBox(const GraphicSpace &gs, float rotation, const Size &image_size)
{
    if (!drawstate.SoftwareRender || (rotation == 0.f))
        return gs.AABB();
    const Point at = gs.TurnedImagePos(image_size);
    return RectWH(at.X, at.Y, image_size.Width, image_size.Height);
}

static Rect SpriteDrawBox(const GraphicSpace &gs, float rotation, const IDriverDependantBitmap *ddb)
{
    return SpriteDrawBox(gs, rotation, Size(ddb->GetWidth(), ddb->GetHeight()));
}

static void add_to_sprite_list(IDriverDependantBitmap *spp, int x, int y, int zorder, uint32_t id = 0u)
{
    add_to_sprite_list(spp, x, y, RectWH(x, y, spp->GetWidth(), spp->GetHeight()), zorder, id);
}

// Sprite drawing order sorting function,
// where equal zorder is resolved by comparing optional IDs too.
static bool spritelistentry_less(const SpriteListEntry &e1, const SpriteListEntry &e2)
{
    return (e1.Z < e2.Z) || ((e1.Z == e2.Z) && (e1.DrawIndex < e2.DrawIndex));
}

static void draw_sprite_list()
{
    std::sort(sprlist.begin(), sprlist.end(), spritelistentry_less);
    thingsToDrawList.insert(thingsToDrawList.end(), sprlist.begin(), sprlist.end());
}

void put_sprite_list_on_screen(bool in_room);
//
//------------------------------------------------------------------------


// Used by GUI renderer to draw images: blended with alpha if the target is 32-bit,
// with transparency otherwise.
void draw_gui_sprite(Bitmap *ds, int pic, int x, int y, BlendMode blend_mode)
{
    draw_gui_sprite(ds, x, y, EngineServices::Current().Sprites[pic], blend_mode);
}

void draw_gui_sprite(Bitmap *ds, int x, int y, Bitmap *sprite, BlendMode blend_mode, int alpha)
{
    if (alpha <= 0)
        return;

    const bool use_alpha = (ds->GetColorDepth() == 32);
    if (use_alpha)
    {
        GfxUtil::DrawSpriteBlend(ds, Point(x, y), sprite, blend_mode, alpha);
    }
    else
    {
        GfxUtil::DrawSpriteWithTransparency(ds, sprite, x, y, alpha);
    }
}

void draw_gui_sprite_flipped(Bitmap *ds, int pic, int x, int y, BlendMode blend_mode, GraphicFlip flip)
{
    draw_gui_sprite_flipped(ds, x, y, EngineServices::Current().Sprites[pic], blend_mode, 0xFF, flip);
}

void draw_gui_sprite_flipped(Bitmap *ds, int x, int y, Bitmap *sprite, BlendMode blend_mode, int alpha,
                             GraphicFlip flip)
{
    if (alpha <= 0)
        return;

    std::unique_ptr<Bitmap> tempspr;
    if (flip != kFlip_None)
    {
        tempspr.reset(new Bitmap(sprite->GetWidth(), sprite->GetHeight(), sprite->GetColorDepth()));
        tempspr->ClearTransparent();
        tempspr->FlipBlt(sprite, 0, 0, flip);
        sprite = tempspr.get();
    }

    if (ds->GetColorDepth() == 32) // ds has alpha?
    {
        GfxUtil::DrawSpriteBlend(ds, Point(x, y), sprite, blend_mode, alpha);
    }
    else
    {
        GfxUtil::DrawSpriteWithTransparency(ds, sprite, x, y, alpha);
    }
}

Bitmap *recycle_bitmap(Bitmap *bimp, int coldep, int wid, int hit, bool make_transparent)
{
    assert(wid > 0 && hit > 0);

    if (bimp != nullptr)
    {
        // same color depth, width and height -> reuse
        if ((bimp->GetColorDepth() == coldep) && (bimp->GetWidth() == wid) && (bimp->GetHeight() == hit))
        {
            bimp->ResetClip();
            if (make_transparent)
            {
                bimp->ClearTransparent();
            }
            return bimp;
        }

        delete bimp;
    }
    bimp = make_transparent ? BitmapHelper::CreateTransparentBitmap(wid, hit, coldep)
                            : BitmapHelper::CreateBitmap(wid, hit, coldep);
    return bimp;
}

void recycle_bitmap(std::unique_ptr<Common::Bitmap> &bimp, int coldep, int wid, int hit, bool make_transparent)
{
    bimp.reset(recycle_bitmap(bimp.release(), coldep, wid, hit, make_transparent));
}

// Allocates texture for the GUI; takes the contexts from its caller, which calls it in the loop over the GUIs
void recreate_drawobj_bitmap(Game &game, EngineServices &services, Bitmap *&raw, IDriverDependantBitmap *&ddb,
                             int width, int height, float rot_degrees)
{
    // Calculate all supported GUI transforms
    Size final_sz =
        drawstate.SoftwareRender ? RotateSizeKeepingParity(Size(width, height), rot_degrees) : Size(width, height);

    if (raw && raw->GetSize() == final_sz)
        return; // all is fine
    delete raw;
    raw = CreateCompatBitmap(game, services, final_sz.Width, final_sz.Height);
    if (ddb != nullptr)
    {
        services.GfxDriver->DestroyDDB(ddb);
        ddb = nullptr;
    }
}

// Get the local tint at the specified X & Y co-ordinates, based on
// room regions and SetAmbientTint
// tint_amnt will be set to 0 if there is no tint enabled
// if this is the case, then light_lev holds the light level (0=none)
void get_local_tint(Game &game, Room &room, int xpp, int ypp, bool use_region_tint, int *tint_amnt, int *tint_r,
                    int *tint_g, int *tint_b, int *tint_lit, int *light_lev)
{
    int tint_level = 0, light_level = 0;
    int tint_amount = 0;
    int tint_red = 0;
    int tint_green = 0;
    int tint_blue = 0;
    int tint_light = 255;

    if (use_region_tint)
    {
        int on_region = 0;

        if ((game.Play.GroundLevelAreasDisabled & GLED_EFFECTS) == 0)
        {
            // check if the player is on a region, to find its
            // light/tint level
            on_region = GetRegionIDAtRoom(room, xpp, ypp, kHit_Interactable);
            if (on_region == 0)
            {
                // when walking, he might just be off a walkable area
                on_region = GetRegionIDAtRoom(room, xpp - 3, ypp, kHit_Interactable);
                if (on_region == 0)
                    on_region = GetRegionIDAtRoom(room, xpp + 3, ypp, kHit_Interactable);
                if (on_region == 0)
                    on_region = GetRegionIDAtRoom(room, xpp, ypp - 3, kHit_Interactable);
                if (on_region == 0)
                    on_region = GetRegionIDAtRoom(room, xpp, ypp + 3, kHit_Interactable);
            }
        }

        if ((on_region > 0) && (on_region < MAX_ROOM_REGIONS))
        {
            light_level = room.Regions[on_region].Light;
            tint_level = room.Regions[on_region].Tint;
        }
        else if (on_region <= 0)
        {
            light_level = room.Regions[0].Light;
            tint_level = room.Regions[0].Tint;
        }

        int tint_sat = (tint_level >> 24) & 0xFF;
        if ((game.Def().BytesPerPixel == 1) || (tint_sat == 0))
            tint_level = 0;

        if (tint_level)
        {
            tint_red = (unsigned char)(tint_level & 0x000ff);
            tint_green = (unsigned char)((tint_level >> 8) & 0x000ff);
            tint_blue = (unsigned char)((tint_level >> 16) & 0x000ff);
            tint_amount = tint_sat;
            tint_light = light_level;
        }

        if (game.Play.IsAmbientTintEnabled)
        {
            if (game.Play.AmbientTintLevel > 0)
            {
                // override with room tint
                tint_red = game.Play.AmbientTintRed;
                tint_green = game.Play.AmbientTintGreen;
                tint_blue = game.Play.AmbientTintBlue;
                tint_amount = game.Play.AmbientTintLevel;
                tint_light = game.Play.AmbientTintLight;
            }
            else
            {
                // override with room light level
                tint_amount = 0;
                light_level = game.Play.AmbientTintLight;
            }
        }
    }

    // copy to output parameters
    *tint_amnt = tint_amount;
    *tint_r = tint_red;
    *tint_g = tint_green;
    *tint_b = tint_blue;
    *tint_lit = tint_light;
    if (light_lev)
        *light_lev = light_level;
}


// Applies the specified RGB Tint or Light Level to the ObjTexture
// for hardware-accelerated renderer
static void apply_tint_or_light_ddb(ObjTexture &objtx, int light_level, int tint_amount, int tint_red, int tint_green,
                                    int tint_blue, int tint_light)
{
    objtx.Ddb->SetTint(tint_red, tint_green, tint_blue, tint_amount);

    if (tint_amount > 0)
    {
        if (tint_light == 0) // luminance of 0 -- pass 1 to enable
            objtx.Ddb->SetLightLevel(1);
        else if (tint_light < 255)
            objtx.Ddb->SetLightLevel(tint_light);
        else
            objtx.Ddb->SetLightLevel(0);
    }
    else
    {
        objtx.Ddb->SetLightLevel(light_level);
    }
}

// Applies the specified RGB Tint or Light Level to the ObjTexture 'actsp'.
// Used for software render mode only.
static void apply_tint_or_light(Game &game, ObjTexture &actsp, int light_level, int tint_amount, int tint_red,
                                int tint_green, int tint_blue, int tint_light, int coldept, Bitmap *blit_from)
{
    const GameDef &game_def = game.Def();
    // In a 256-color game, we cannot do tinting or lightening
    // (but we can do darkening, if light_level < 0)
    if (game_def.BytesPerPixel == 1)
    {
        if ((light_level > 0) || (tint_amount != 0))
            return;
    }

    // we can only do tint/light if the color depths match
    if (game_def.GetColorDepth() == actsp.Bmp->GetColorDepth())
    {
        std::unique_ptr<Bitmap> oldwas;
        // if the caller supplied a source bitmap, ->Blit from it
        // (used as a speed optimisation where possible)
        if (blit_from)
            oldwas.reset(blit_from);
        // otherwise, make a new target bmp
        else
        {
            oldwas = std::move(actsp.Bmp);
            actsp.Bmp.reset(BitmapHelper::CreateBitmap(oldwas->GetWidth(), oldwas->GetHeight(), coldept));
        }
        Bitmap *active_spr = actsp.Bmp.get();

        if (tint_amount)
        {
            // It is an RGB tint
            tint_image(active_spr, oldwas.get(), tint_red, tint_green, tint_blue, tint_amount, tint_light);
        }
        else
        {
            // the RGB values passed to set_my_trans_blender decide whether it will darken
            // or lighten sprites ( <128=darken, >128=lighten). The parameter passed
            // to LitBlendBlt defines how much it will be darkened/lightened by.

            int lit_amnt;
            active_spr->FillTransparent();
            // It's a light level, not a tint
            if (game_def.BytesPerPixel == 1)
            {
                // 256-col
                lit_amnt = 255 + light_level;
            }
            else
            {
                // true-color
                if (light_level < 0)
                    set_my_trans_blender(0, 0, 0, 0);
                else
                    set_my_trans_blender(255, 255, 255, 0);
                lit_amnt = abs(light_level);
            }

            active_spr->LitBlendBlt(oldwas.get(), 0, 0, lit_amnt);
        }

        if (oldwas.get() == blit_from)
            oldwas.release();
    }
    else if (blit_from)
    {
        // sprite color depth != game color depth, so don't try and tint
        // but we do need to do something, so copy the source
        Bitmap *active_spr = actsp.Bmp.get();
        active_spr->Blit(blit_from, 0, 0, 0, 0, active_spr->GetWidth(), active_spr->GetHeight());
    }
}

// Generates a transformed sprite, using src image and parameters;
// * if transformation is necessary - writes into dst and returns dst;
// * if no transformation is necessary - simply returns src;
// Used for software render mode only.
static Bitmap *transform_sprite(Game &game, Bitmap *src, std::unique_ptr<Bitmap> &dst,
                                std::unique_ptr<Bitmap> (&transform_bmp)[2], const Size &scale_sz, float rotation = 0.f,
                                GraphicFlip flip = Common::kFlip_None)
{
    assert(!scale_sz.IsNull());

    if ((src->GetSize() == scale_sz) && (rotation == 0.f) && (flip == kFlip_None))
        return src; // No transform: return source image

    std::unique_ptr<Bitmap> &scale_bmp = transform_bmp[0];
    std::unique_ptr<Bitmap> &rot_bmp = transform_bmp[1];

    Bitmap *use_src = src;
    Size dst_sz = scale_sz;
    if (rotation != 0.f)
    {
        // Rotate the future scale size, as it will need to accomodate
        dst_sz = RotateSizeKeepingParity(dst_sz, rotation);
        // Calculate rotated size of the source image, and do RotateBlt
        const Size rot_sz = RotateSizeKeepingParity(use_src->GetSize(), rotation);
        recycle_bitmap(rot_bmp, use_src->GetColorDepth(), rot_sz.Width, rot_sz.Height, true);
        // If only ONE flip is requested, then inverse the rotation
        if (flip == kFlip_Horizontal || flip == kFlip_Vertical)
            rotation = -rotation;
        rot_bmp->RotateBlt(use_src, rotation); // clockwise, about the centre
        use_src = rot_bmp.get();
    }

    recycle_bitmap(dst, src->GetColorDepth(), dst_sz.Width, dst_sz.Height, true);
    if (src->GetSize() != dst_sz)
    {
        // If scaled: first scale then optionally flip
        // 8-bit support: ensure that anti-aliasing routines have a palette
        // to use for mapping while faded out.
        // FIXME: investigate if this may be moved out and not repeated, or at least passed as a parameter!
        const bool do_select_palette = (game.RoomChange.InNewRoom != kEnterRoom_None) && game.Play.ShouldAASprites() &&
                                       (src->GetColorDepth() == 1);
        if (do_select_palette)
            select_palette(game.Palette);

        if (flip != kFlip_None)
        {
            // TODO: "flip self" function could have allowed to optimize this
            recycle_bitmap(scale_bmp, use_src->GetColorDepth(), dst_sz.Width, dst_sz.Height, true);
            if (game.Play.ShouldAASprites() && (src->GetColorDepth() < 32))
                scale_bmp->AAStretchBlt(use_src, RectWH(dst_sz), kBitmap_Transparency);
            else
                scale_bmp->StretchBlt(use_src, RectWH(dst_sz), kBitmap_Transparency);
            dst->FlipBlt(scale_bmp.get(), 0, 0, flip);
        }
        else
        {
            if (game.Play.ShouldAASprites() && (src->GetColorDepth() < 32))
                dst->AAStretchBlt(use_src, RectWH(dst_sz), kBitmap_Transparency);
            else
                dst->StretchBlt(use_src, RectWH(dst_sz), kBitmap_Transparency);
        }

        if (do_select_palette)
            unselect_palette();
    }
    else
    {
        // If not scaled, then simply blit flipped or plainly
        dst->FlipBlt(use_src, 0, 0, flip);
    }
    return dst.get(); // return transformed result
}

// Draws the specified 'sppic' sprite onto ObjTexture 'actsp' at the specified
// width and height, and flips the sprite if necessary.
// If any transformation was necessary, then writes the result into ObjTexture.
// Returns if any transformation was done.
// Used for software render mode only.
static bool transform_sprite(Game &game, EngineServices &services, ObjTexture &actsp, int sppic, const Size &scale_sz,
                             float rotation, GraphicFlip flip)
{
    Bitmap *src = services.Sprites[sppic];
    Bitmap *result = transform_sprite(game, src, actsp.Bmp, actsp.TempBmp, scale_sz, rotation, flip);
    return result != src;
}

// Prepares the ObjTexture 'actsp' for an arbitrary room entity.
// Records visual parameters in ObjectCache 'objsav'.
// Returns true if actsp's raw image was not changed and actsps is still
// intact from last time; false otherwise, which means that the raw bitmap
// was redrawn.
// Hardware-accelerated renderers always return true, because they do not
// require preparing the raw bitmap.
// Except if force_software is set, in which case even HW renderers
// construct the image in software mode as well.
static bool construct_object_gfx(Game &game, Room &room, EngineServices &services, const ViewFrame *vf, int pic,
                                 const Size &scale_size,
                                 int tint_flags,            // OBJF_* flags related to using tint and light fx
                                 const ObjectCache &objsrc, // source item to acquire values from
                                 ObjectCache &objsav,       // cache item to use
                                 ObjTexture &actsp,         // object texture to draw upon
                                 bool optimize_by_position, // allow to optimize walk-behind merging using object's pos
                                 bool force_software)
{
    const bool use_hw_transform = !force_software && !drawstate.SoftwareRender;

    int tint_red, tint_green, tint_blue;
    int tint_level, tint_light, light_level;
    tint_red = tint_green = tint_blue = tint_level = tint_light = light_level = 0;

    if (tint_flags & OBJF_HASTINT)
    {
        // object specific tint, use it
        tint_red = objsrc.tintr;
        tint_green = objsrc.tintg;
        tint_blue = objsrc.tintb;
        tint_level = objsrc.tintamnt;
        tint_light = objsrc.tintlight;
        light_level = 0;
    }
    else if (tint_flags & OBJF_HASLIGHT)
    {
        light_level = objsrc.tintlight;
    }
    else
    {
        // get the ambient or region tint
        get_local_tint(game, room, objsrc.x, objsrc.y, (tint_flags & OBJF_USEREGIONTINTS) != 0, &tint_level, &tint_red,
                       &tint_green, &tint_blue, &tint_light, &light_level);
    }

    // check whether the image should be flipped
    GraphicFlip use_flip = kFlip_None;
    int specialpic = pic;
    if (vf && (vf->Sprite == pic) && GfxDef::FlagsHaveFlip(vf->Flags))
    {
        use_flip = GfxDef::GetFlipFromFlags(vf->Flags);
        specialpic = -pic;
    }

    actsp.SpriteID = pic; // for texture sharing

    // Hardware accelerated mode: always use original sprite and apply texture transform
    if (use_hw_transform)
    {
        // HW acceleration
        const bool is_texture_intact = (objsav.sppic == specialpic) && !actsp.IsChangeNotified();
        objsav.sppic = specialpic;
        objsav.tintamnt = tint_level;
        objsav.tintr = tint_red;
        objsav.tintg = tint_green;
        objsav.tintb = tint_blue;
        objsav.tintlight = tint_light;
        objsav.lightlev = light_level;
        objsav.zoom = objsrc.zoom;
        objsav.rotation = objsrc.rotation;
        objsav.pivotx = objsrc.pivotx;
        objsav.pivoty = objsrc.pivoty;
        objsav.flip = use_flip;
        return is_texture_intact;
    }

    //
    // Software mode below
    //
    // They want to draw it in software mode with the hw driver, so force a redraw (???)
    if (!drawstate.SoftwareRender)
    {
        objsav.sppic = INT32_MIN;
    }

    // If we have the image cached, use it
    if ((objsav.image != nullptr) && (objsav.sppic == specialpic) &&
        // not a dynamic sprite, or not sprite modified lately
        (!actsp.IsChangeNotified()) && (objsav.tintamnt == tint_level) && (objsav.tintlight == tint_light) &&
        (objsav.tintr == tint_red) && (objsav.tintg == tint_green) && (objsav.tintb == tint_blue) &&
        (objsav.lightlev == light_level) && (objsav.zoom == objsrc.zoom) && (objsav.rotation == objsrc.rotation) &&
        (objsav.pivotx == objsrc.pivotx) && (objsav.pivoty == objsrc.pivoty) && (objsav.flip == use_flip))
    {
        // If the image is the same, we can use it cached
        if ((drawstate.WalkBehindMethod != DrawOverCharSprite) && (actsp.Bmp != nullptr))
        {
            return true;
        }
        // Check if the X & Y co-ords are the same, too -- if so, there
        // is scope for further optimisations
        if (optimize_by_position && (objsav.x == objsrc.x) && (objsav.y == objsrc.y) && (actsp.Bmp != nullptr) &&
            (room.WalkBehindBaselinesChanged == 0))
        {
            return true;
        }
        recycle_bitmap(actsp.Bmp, objsav.image->GetColorDepth(), objsav.image->GetWidth(), objsav.image->GetHeight());
        actsp.Bmp->Blit(objsav.image.get(), 0, 0);
        return false; // image was modified
    }

    // Not cached, so draw the image
    Bitmap *sprite = services.Sprites[pic];
    const int coldept = sprite->GetColorDepth();
    const int src_sprwidth = sprite->GetWidth();
    const int src_sprheight = sprite->GetHeight();
    // draw the base sprite, scaled and flipped as appropriate
    bool actsps_used = transform_sprite(game, services, actsp, pic, scale_size, objsrc.rotation, use_flip);
    if (!actsps_used)
    {
        // ensure actsp.Bmp exists: this is the software path, reached by a HW driver only with force_software,
        // and the texture is then made from actsp.Bmp
        recycle_bitmap(actsp.Bmp, coldept, src_sprwidth, src_sprheight);
    }

    // apply tints or lightenings where appropriate, else just copy the source bitmap
    if ((tint_level > 0) || (light_level != 0))
    {
        // direct read from source bitmap, where possible
        Bitmap *blit_from = nullptr;
        if (!actsps_used)
            blit_from = sprite;

        apply_tint_or_light(game, actsp, light_level, tint_level, tint_red, tint_green, tint_blue, tint_light, coldept,
                            blit_from);
    }
    else if (!actsps_used)
    {
        // no scaling, flipping or tinting was done, so just blit it normally
        actsp.Bmp->Blit(sprite, 0, 0);
    }

    // Create the cached image and store it
    recycle_bitmap(objsav.image, actsp.Bmp->GetColorDepth(), actsp.Bmp->GetWidth(), actsp.Bmp->GetHeight());
    objsav.image->Blit(actsp.Bmp.get(), 0, 0);
    objsav.sppic = specialpic;
    objsav.tintamnt = tint_level;
    objsav.tintr = tint_red;
    objsav.tintg = tint_green;
    objsav.tintb = tint_blue;
    objsav.tintlight = tint_light;
    objsav.lightlev = light_level;
    objsav.zoom = objsrc.zoom;
    objsav.rotation = objsrc.rotation;
    objsav.pivotx = objsrc.pivotx;
    objsav.pivoty = objsrc.pivoty;
    objsav.flip = use_flip;
    objsav.x = objsrc.x;
    objsav.y = objsrc.y;
    return false; // image was modified
}

// Do last time setup to the ObjTexture 'actsp', prepare the final texture.
// Applies walk-behinds to an object's raw bitmap if necessary (software mode);
// update the object's texture from the sprite if necessary,
// apply texture parameters from ObjectCache 'objsav'.
// - atx and aty are coordinates of the top-left object's corner in the room;
// - usebasel is object's z-order, it may be modified within the function;
// TODO: possibly makes sense to split this function into parts later.
void prepare_and_add_object_gfx(Room &room, const ObjectCache &objsav, ObjTexture &actsp, bool actsp_modified,
                                const Size &scale_size, int atx, int aty, int &usebasel, bool use_walkbehinds,
                                Pointf origin, int alpha, BlendMode blend_mode, int shader_id, bool hw_accel)
{
    // Handle the walk-behinds, according to the WalkBehindMethod.
    // This potentially may edit actsp's raw bitmap if actsp_modified is set.
    if (use_walkbehinds)
    {
        // Only merge sprite with the walk-behinds in software mode
        if ((drawstate.WalkBehindMethod == DrawOverCharSprite) && (actsp_modified))
        {
            walkbehinds_cropout(room, actsp.Bmp.get(), atx, aty, usebasel);
        }
    }
    else
    {
        // Ignore walk-behinds by shifting baseline to a larger value
        // TODO: make sure a walk-behind baseline can never exceed room.Height,
        // or this shifted baseline will not be above it
        if (drawstate.WalkBehindMethod == DrawAsSeparateSprite)
        {
            usebasel += room.Height;
        }
    }

    // Sync object texture with the raw sprite bitmap.
    if ((actsp.Ddb == nullptr) || (actsp_modified))
    {
        sync_object_texture(actsp);
#if (AGS_PLATFORM_DEBUG)
        actsp.Ddb->SetTag(objsav.tag);
#endif
    }

    // Now when we have a ready texture, assign texture properties
    // (transform, effects, and so forth)
    assert(actsp.Ddb);
    actsp.Ddb->SetOrigin(origin.X, origin.Y);
    if (hw_accel)
    {
        actsp.Ddb->SetStretch(scale_size.Width, scale_size.Height);
        // draw at the exact zoom, so that frames of different sizes keep their pixels around the origin
        actsp.Ddb->SetScaleRatio(objsav.zoom, 100);
        // a loop and its mirrored copy turn around the same texel (as Character and RoomObject place them)
        actsp.Ddb->SetOriginRule(kOriginRule_MirrorAround);
        actsp.Ddb->SetRotation(objsav.rotation);
        actsp.Ddb->SetPivot(objsav.pivotx, objsav.pivoty);
        actsp.Ddb->SetFlip(objsav.flip);
        apply_tint_or_light_ddb(actsp, objsav.lightlev, objsav.tintamnt, objsav.tintr, objsav.tintg, objsav.tintb,
                                objsav.tintlight);
    }

    actsp.Ddb->SetAlpha(alpha);
    actsp.Ddb->SetBlendMode(blend_mode);
    actsp.Ddb->SetShader(shaderInstances[shader_id]);
}

// Prepares a actsps element for RoomObject; updates object cache.
// Software mode draws an actual bitmap in actsp, hardware mode only
// assigns parameters, which may further be assigned to a texture.
bool construct_object_gfx(Game &game, Room &room, EngineServices &services, int obj_id, bool force_software)
{
    const RoomObject &obj = room.Objects[obj_id];
    const int sprite_id = services.Sprites.DoesSpriteExist(obj.Sprite) ? obj.Sprite : 0;

    ObjectCache objsrc(sprite_id, obj.TintRed, obj.TintGreen, obj.TintBlue, obj.TintLevel, obj.TintLight, 0 /* skip */,
                       ScalePercent(obj.Scale), obj.Rotation, kFlip_None /* skip */, obj.X, obj.Y);
    objsrc.pivotx = obj.Pivot.X + (static_cast<float>(obj.PivotOffset.X) / obj.Width);
    objsrc.pivoty = obj.Pivot.Y + (static_cast<float>(obj.PivotOffset.Y) / obj.Height);

    return construct_object_gfx(game, room, services,
                                (obj.View != UINT16_MAX) ? &game.Views[obj.View].Loops[obj.Loop].Frames[obj.Frame]
                                                         : nullptr,
                                sprite_id, Size(obj.Width, obj.Height), obj.Flags & OBJF_TINTLIGHTMASK, objsrc,
                                objcache[obj_id], actsps[obj_id], true, force_software);
}

void prepare_objects_for_drawing()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    Room &room = Room::Current();
    set_our_eip(32);
    const bool hw_accel = !drawstate.SoftwareRender;

    for (uint32_t obj_id = 0; obj_id < room.State->Objects.size(); ++obj_id)
    {
        const RoomObject &obj = room.Objects[obj_id];
        if (!obj.is_displayed())
            continue; // disabled or invisible
        if ((obj.X >= room.Width) || (obj.Y < 1))
            continue; // offscreen

        eip_guinum = obj_id;
        const ObjectCache &objsav = objcache[obj_id];
        ObjTexture &actsp = actsps[obj_id];

        int usebasel = obj.get_baseline();

        // Generate raw bitmap in ObjTexture and store parameters in ObjectCache.
        const bool actsp_modified = !construct_object_gfx(game, room, services, obj_id, false);
        // we must use actual image's top-left position here
        const Rect aabb = SpriteDrawBox(obj.GetGraphicSpace(), obj.Rotation, hw_accel ? Size() : actsp.Bmp->GetSize());
        const int imgx = aabb.Left;
        const int imgy = aabb.Top;
        // Prepare the object texture
        prepare_and_add_object_gfx(room, objsav, actsp, actsp_modified, Size(obj.Width, obj.Height), imgx, imgy,
                                   usebasel, (obj.Flags & OBJF_NOWALKBEHINDS) == 0, obj.GraphicAnchor, obj.Opacity,
                                   obj.BlendMode, obj.ShaderID, hw_accel);
        // Finally, add the texture to the draw list
        // FIXME: find a way to achieve this without manually coding scaling of the offset here;
        // also see fixme comment to GraphicSpace struct.
        // FIXME: can't we just use anything saved (e.g. when updating GraphicSpace) here?
        // why do we have to recalculate these offsets in multiple places?!!
        const int objx = obj.X + (obj.FrameOffsetX + obj.GraphicOffset.X) * ScalePercent(obj.Scale) / 100;
        const int objy = obj.Y + (obj.FrameOffsetY + obj.GraphicOffset.Y) * ScalePercent(obj.Scale) / 100;
        add_to_sprite_list(actsp.Ddb, objx, objy, aabb, usebasel, actsp.DrawIndex);
    }
}


// Draws srcimg onto ds, tinting to the specified level
// Totally overwrites the contents of the destination image
void tint_image(Bitmap *ds, Bitmap *srcimg, int red, int grn, int blu, int light_level, int luminance)
{
    if ((srcimg->GetColorDepth() != ds->GetColorDepth()) || (srcimg->GetColorDepth() <= 8))
    {
        debug_script_warn("Image tint failed - images must both be same color depth and not 8-bit");
        // the caller expects something to have been copied
        ds->Blit(srcimg, 0, 0, 0, 0, srcimg->GetWidth(), srcimg->GetHeight());
        return;
    }

    // For performance reasons, we have a seperate blender for
    // when light is being adjusted and when it is not.
    // If luminance >= 255, then normal brightness, otherwise darken
    if (luminance >= 255)
        SetColorizeBlender(red, grn, blu);
    else
        SetColorizeDimBlender(red, grn, blu);

    if (light_level >= 255)
    {
        // fully colorised
        ds->FillTransparent();
        ds->LitBlendBlt(srcimg, 0, 0, luminance);
    }
    else
    {
        // light_level is between -255 and 255 normally; 0-255 in
        // this case when it's a RGB tint

        // Copy the image to the new bitmap
        ds->Blit(srcimg, 0, 0, 0, 0, srcimg->GetWidth(), srcimg->GetHeight());
        // Render the colorised image to a temporary bitmap,
        // then transparently draw it over the original image
        Bitmap *finaltarget =
            BitmapHelper::CreateTransparentBitmap(srcimg->GetWidth(), srcimg->GetHeight(), srcimg->GetColorDepth());
        finaltarget->LitBlendBlt(srcimg, 0, 0, luminance);

        // customized trans blender to preserve alpha channel
        set_my_trans_blender(0, 0, 0, light_level);
        ds->TransBlendBlt(finaltarget, 0, 0);
        delete finaltarget;
    }
}


// Prepares a actsps element for Character; updates character cache.
// Software mode draws an actual bitmap in actsp, hardware mode only
// assigns parameters, which may further be assigned to a texture.
bool construct_char_gfx(Game &game, Room &room, EngineServices &services, int char_id, bool force_software)
{
    const Character &ch = game.Characters[char_id];
    const ViewFrame *vf = &game.Views[ch.View].Loops[ch.Loop].Frames[ch.Frame];
    const int pic = services.Sprites.DoesSpriteExist(vf->Sprite) ? vf->Sprite : 0;

    ObjectCache chsrc(pic, ch.TintRed, ch.TintGreen, ch.TintBlue, ch.TintLevel, ch.TintLight, 0 /* skip */,
                      ScalePercent(ch.Scale), ch.Rotation, kFlip_None /* skip */, ch.X, ch.Y);
    chsrc.pivotx = ch.Pivot.X + (static_cast<float>(ch.PivotOffset.X) / ch.Width);
    chsrc.pivoty = ch.Pivot.Y + (static_cast<float>(ch.PivotOffset.Y) / ch.Height);

    return construct_object_gfx(
        game, room, services, vf, pic, Size(ch.Width, ch.Height), CharFlagsToObjFlags(ch.Flags) & OBJF_TINTLIGHTMASK,
        chsrc, charcache[char_id], actsps[char_id + ACTSP_OBJSOFF],
        false, // characters cannot optimize by pos, probably because of z coord and view offsets (?)
        force_software);
}

void prepare_characters_for_drawing()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Room &room = Room::Current();
    set_our_eip(33);
    const bool hw_accel = !drawstate.SoftwareRender;

    // draw characters
    for (int char_id = 0; char_id < game_def.CharacterCount; ++char_id)
    {
        const Character &ch = game.Characters[char_id];
        if (!ch.is_displayed())
            continue; // disabled or not visible
        if (ch.Room != game.DisplayedRoom)
            continue; // in another room

        eip_guinum = char_id;
        const ObjectCache &chsav = charcache[char_id];
        ObjTexture &actsp = actsps[char_id + ACTSP_OBJSOFF];

        int usebasel = ch.get_baseline();

        // Generate raw bitmap in ObjTexture and store parameters in ObjectCache.
        const bool actsp_modified = !construct_char_gfx(game, room, services, char_id, false);
        // we must use actual image's top-left position here
        const Rect aabb = SpriteDrawBox(ch.GetGraphicSpace(), ch.Rotation, hw_accel ? Size() : actsp.Bmp->GetSize());
        const int imgx = aabb.Left;
        const int imgy = aabb.Top;
        // Prepare the object texture
        prepare_and_add_object_gfx(room, chsav, actsp, actsp_modified, Size(ch.Width, ch.Height), imgx, imgy, usebasel,
                                   (ch.Flags & CHF_NOWALKBEHINDS) == 0, ch.EffectiveAnchor, ch.Opacity, ch.BlendMode,
                                   ch.ShaderID, hw_accel);
#if (AGS_PLATFORM_DEBUG)
        actsp.Ddb->SetTag(String::FromFormat("CHAR%d:%s", ch.ID, ch.ScriptName.GetCStr()));
#endif
        // Finally, add the texture to the draw list
        // FIXME: find a way to achieve this without manually coding scaling of the offset here;
        // also see fixme comment to GraphicSpace struct.
        // FIXME: can't we just use anything saved (e.g. when updating GraphicSpace) here?
        // why do we have to recalculate these offsets in multiple places?!!
        const int charx = ch.X + (ch.FrameOffsetX + ch.EffectiveOffset.X) * ScalePercent(ch.OffsetScale) / 100;
        const int chary = ch.Y + (-ch.Z + ch.FrameOffsetY + ch.EffectiveOffset.Y) * ScalePercent(ch.OffsetScale) / 100;
        add_to_sprite_list(actsp.Ddb, charx, chary, aabb, usebasel, actsp.DrawIndex);
    }
}

Bitmap *get_cached_character_image(int char_id)
{
    return actsps[char_id + ACTSP_OBJSOFF].Bmp.get();
}

Bitmap *get_cached_object_image(int obj_id)
{
    return actsps[obj_id].Bmp.get();
}

void add_walkbehind_image(size_t index, Common::Bitmap *bmp, int x, int y)
{
    if (walkbehindobj.size() <= index)
        walkbehindobj.resize(index + 1);
    walkbehindobj[index].Bmp.reset(); // don't store bitmap if added this way
    walkbehindobj[index].Ddb = recycle_ddb_bitmap(walkbehindobj[index].Ddb, bmp);
    walkbehindobj[index].Pos = Point(x, y);
}


static void add_roomovers_for_drawing()
{
    auto &overs = get_overlays();
    for (auto &over : overs)
    {
        if (over.GetID() < 0)
            continue; // empty slot
        if (!over.IsRoomLayer())
            continue; // not a room layer
        if (!over.IsVisible())
            continue; // not visible
        if (over.GetOpacity() == 0)
            continue; // skip fully transparent
        const Point draw_pos = over.GetDrawPos();
        IDriverDependantBitmap *ddb = overtxs[over.GetID()].Ddb;
        add_to_sprite_list(ddb, draw_pos.X, draw_pos.Y, SpriteDrawBox(over.GetGraphicSpace(), over.GetRotation(), ddb),
                           over.GetZOrder(), overtxs[over.GetID()].DrawIndex);
    }
}

// Compiles a list of room sprites (characters, objects, background)
void prepare_room_sprites()
{
    EngineServices &services = EngineServices::Current();
    Room &room = Room::Current();
    // Background sprite is required for the non-software renderers always,
    // and for software renderer in case there are overlapping viewports.
    // Note that software DDB is just a tiny wrapper around bitmap, so overhead is negligible.
    if (current_background_is_dirty || !roomBackgroundBmp)
    {
        roomBackgroundBmp = recycle_ddb_bitmap(roomBackgroundBmp, room.BgImages[room.BgFrame].get(), true /*opaque*/);
    }
    if (drawstate.FullFrameRedraw)
    {
        if (current_background_is_dirty || room.WalkBehindsCachedForBgNum != room.BgFrame)
        {
            if (drawstate.WalkBehindMethod == DrawAsSeparateSprite)
            {
                walkbehinds_generate_sprites();
            }
        }
        roomBackgroundBmp->SetShader(shaderInstances[room.State->BgShaderID]);
        add_thing_to_draw(roomBackgroundBmp, 0, 0);
    }
    current_background_is_dirty = false; // Note this is only place where this flag is checked

    clear_sprite_list();

    if ((services.Debug.Flags & DBG_NOOBJECTS) == 0)
    {
        prepare_objects_for_drawing();
        prepare_characters_for_drawing();
        add_roomovers_for_drawing();

        if ((services.Debug.Flags & DBG_NODRAWSPRITES) == 0)
        {
            set_our_eip(34);

            if (drawstate.WalkBehindMethod == DrawAsSeparateSprite)
            {
                for (size_t wb = 1 /* 0 is "no area" */; (wb < MAX_WALK_BEHINDS) && (wb < walkbehindobj.size()); ++wb)
                {
                    const auto &wbobj = walkbehindobj[wb];
                    if (wbobj.Ddb)
                    {
                        add_to_sprite_list(wbobj.Ddb, wbobj.Pos.X, wbobj.Pos.Y, room.WalkBehinds[wb].Baseline, 0u);
                        // when baselines are equal, walk-behinds must be sorted back, so draw index = 0
                    }
                }
            }

            if (pl_any_want_hook(kPluginEvt_PreScreenDraw))
                add_render_stage(kPluginEvt_PreScreenDraw);

            draw_sprite_list();
        }
    }
    set_our_eip(36);

    // Debug room overlay
    update_room_debug();
    if ((debugRoomMask != kRoomAreaNone) && debugRoomMaskObj.Ddb)
        add_thing_to_draw(debugRoomMaskObj.Ddb, 0, 0);
    if ((debugMoveListChar >= 0) && debugMoveListObj.Ddb)
        add_thing_to_draw(debugMoveListObj.Ddb, 0, 0);

    if (pl_any_want_hook(kPluginEvt_PostRoomDraw))
        add_render_stage(kPluginEvt_PostRoomDraw);
}

// Draws the black surface behind (or rather between) the room viewports
void draw_preroom_background()
{
    if (drawstate.FullFrameRedraw)
        return;
    update_black_invreg_and_reset(EngineServices::Current().GfxDriver->GetMemoryBackBuffer());
}

// Draws the room background on the given surface.
//
// NOTE that this is **strictly** for software rendering.
// ds is a full game screen surface, and roomcam_surface is a surface for drawing room camera content to.
// ds and roomcam_surface may be the same bitmap.
// no_transform flag tells to copy dirty regions on roomcam_surface without any coordinate conversion
// whatsoever.
static PBitmap draw_room_background(const Viewport *view)
{
    Room &room = Room::Current();
    set_our_eip(31);

    // For the sake of software renderer, if there is any kind of camera transform required
    // except screen offset, we tell it to draw on separate bitmap first with zero transformation.
    // There have been few reasons for this in the past, primary being that Allegro does not support
    // StretchBlt between different color depths, but that one may be not relevant now.
    // See Also: comment inside ALSoftwareGraphicsDriver::RenderToBackBuffer().
    const int view_index = view->GetID();
    Bitmap *ds = EngineServices::Current().GfxDriver->GetMemoryBackBuffer();
    // If separate bitmap was prepared for this view/camera pair then use it, draw untransformed
    // and blit transformed whole surface later.
    const bool draw_to_camsurf = CameraDrawData[view_index].Frame != nullptr;
    Bitmap *roomcam_surface = draw_to_camsurf ? CameraDrawData[view_index].Frame.get() : ds;
    {
        // For software renderer: copy dirty rects onto the virtual screen.
        // TODO: that would be SUPER NICE to reorganize the code and move this operation into SoftwareGraphicDriver somehow.
        // Because basically we duplicate sprite batch transform here.

        auto camera = view->GetCamera();
        set_invalidrects_cameraoffs(view_index, camera->GetRect().Left, camera->GetRect().Top);

        // TODO: measure this call. An old note said it took up to 50% of the game CPU time at
        // high resolutions and color depths; that was never measured on the current code
        update_room_invreg_and_reset(view_index, roomcam_surface, room.BgImages[room.BgFrame].get(), draw_to_camsurf);
    }

    return CameraDrawData[view_index].Frame;
}


struct DrawFPS
{
    IDriverDependantBitmap *ddb = nullptr;
    std::unique_ptr<Bitmap> bmp;
    int font = -1; // in case normal font changes at runtime
} gl_DrawFPS;

void dispose_engine_overlay()
{
    gl_DrawFPS.bmp.reset();
    if (gl_DrawFPS.ddb)
        EngineServices::Current().GfxDriver->DestroyDDB(gl_DrawFPS.ddb);
    gl_DrawFPS.ddb = nullptr;
    gl_DrawFPS.font = -1;
}

void draw_fps(const Rect &viewport)
{
    Game &game = Game::Current();
    // We may be at preload pic display, where nor game updates neither re-renders are run.
    if (!is_runtime_set())
        return;

    const int font = game.Play.NormalFont;
    auto &fps_display = gl_DrawFPS.bmp;
    if (fps_display == nullptr || gl_DrawFPS.font != font)
    {
        recycle_bitmap(fps_display, game.Def().GetColorDepth(), viewport.GetWidth(),
                       (get_font_surface_height_outlined(font) + 5));
        gl_DrawFPS.font = font;
    }

    fps_display->ClearTransparent();
    const color_t text_color = GUI::GetStandardColorForBitmap(14);
    char base_buffer[20];
    if (!isTimerFpsMaxed())
    {
        snprintf(base_buffer, sizeof(base_buffer), "%d", game.FramesPerSecond);
    }
    else
    {
        snprintf(base_buffer, sizeof(base_buffer), "unlimited");
    }

    char fps_buffer[60];
    // Don't display fps if we don't have enough information (because loop count was just reset)
    const float fps = get_real_fps();
    const uint32_t time_ms = get_runtime_ms();
    const uint32_t loopcounter = get_loop_counter();
    if (!std::isnan(fps))
    {
        snprintf(fps_buffer, sizeof(fps_buffer), "FPS: %2.1f / %s", fps, base_buffer);
    }
    else
    {
        snprintf(fps_buffer, sizeof(fps_buffer), "FPS: --.- / %s", base_buffer);
    }
    char loop_buffer[128];
    snprintf(loop_buffer, sizeof(loop_buffer), "Loop %u Time %.2f", loopcounter, time_ms * 0.001f);

    int text_off = get_font_surface_vextent(font).first; // TODO: a generic function that accounts for this?
    wouttext_outline(fps_display.get(), 1, 1 - text_off, font, text_color, fps_buffer);
    wouttext_outline(fps_display.get(), viewport.GetWidth() / 2, 1 - text_off, font, text_color, loop_buffer);

    gl_DrawFPS.ddb = recycle_ddb_bitmap(gl_DrawFPS.ddb, gl_DrawFPS.bmp.get());
    int yp = viewport.GetHeight() - fps_display->GetHeight();
    EngineServices::Current().GfxDriver->DrawSprite(1, yp, gl_DrawFPS.ddb);
    invalidate_sprite_glob(1, yp, gl_DrawFPS.ddb);
}

// Draw GUI controls as separate sprites, each on their own texture
static void construct_guictrl_tex(Game &game, GUIMain &gui)
{
    const GameDef &game_def = game.Def();
    if (GUI::ShouldSkipControls(&gui))
        return; // don't draw GUI controls

    int draw_index = guiobjddbref[gui.GetID()];
    for (int i = 0; i < gui.GetControlCount(); ++i, ++draw_index)
    {
        GUIControl *obj = gui.GetControl(i);
        if (!GUI::IsGUIVisible(obj) || // not visible, or hidden by disabled state
            (obj->GetSize().IsNull()))
            continue;
        if (!obj->HasChanged())
            continue;

        auto &objbg = guiobjbg[draw_index];
        Rect obj_surf = obj->CalcGraphicRect(GUI::Options.ClipControls);
        recycle_bitmap(objbg.Bmp, game_def.GetColorDepth(), obj_surf.GetWidth(), obj_surf.GetHeight(), true);
        obj->Draw(objbg.Bmp.get(), -obj_surf.Left, -obj_surf.Top);

        sync_object_texture(objbg);
        objbg.Off = Point(obj_surf.GetLT());
        obj->ClearChanged();
    }
}

// Push gui bg & controls textures for the render to the corresponding render target
static void draw_gui_controls_batch(Game &game, EngineServices &services, int gui_id)
{
    auto *gui_rtex = gui_render_tex[gui_id];
    assert(gui_rtex);
    const auto &gui = game.Guis[gui_id];
    auto *gui_bg = guibg[gui_id].Ddb;
    // Create a sub-batch
    services.GfxDriver->BeginSpriteBatch(gui_rtex, RectWH(0, 0, gui_bg->GetWidth(), gui_bg->GetHeight()),
                                         SpriteTransform(), kFlip_None);
    // Add GUI itself
    services.GfxDriver->DrawSprite(0, 0, gui_bg);

    // Don't draw child controls at all if disabled with kGuiDis_Blackout style
    if (GUI::ShouldSkipControls(&gui))
    {
        services.GfxDriver->EndSpriteBatch();
        return;
    }

    // Add all the GUI controls
    const int draw_index = guiobjddbref[gui_id];
    for (const auto &obj_id : gui.GetControlsDrawOrder())
    {
        GUIControl *obj = gui.GetControl(obj_id);
        if (!GUI::IsGUIVisible(obj) || // not visible, or hidden by disabled state
            (obj->GetSize().IsNull()))
            continue;

        const auto &obj_tx = guiobjbg[draw_index + obj_id];
        auto *obj_ddb = obj_tx.Ddb;
        assert(obj_ddb); // Test for missing texture, might happen if not marked for update
        if (!obj_ddb)
            continue;
        obj_ddb->SetAlpha(obj->GetOpacity());
        obj_ddb->SetBlendMode(obj->GetBlendMode());
        obj_ddb->SetOrigin(0.f, 0.f);
        obj_ddb->SetStretch(obj_ddb->GetWidth() * obj->GetScale().X, obj_ddb->GetHeight() * obj->GetScale().Y);
        obj_ddb->SetRotation(obj->GetRotation());
        obj_ddb->SetShader(shaderInstances[obj->GetShaderID()]);
        // FIXME: find a way to achieve this without manually coding scaling of the offset here;
        // also see fixme comment to GraphicSpace struct.
        const int objx = obj->GetX() + obj_tx.Off.X * obj->GetScale().X;
        const int objy = obj->GetY() + obj_tx.Off.Y * obj->GetScale().Y;
        services.GfxDriver->DrawSprite(objx, objy, obj_ddb);
    }
    services.GfxDriver->EndSpriteBatch();
}

// Draw GUI and overlays of all kinds, anything outside the room space
void draw_gui_and_overlays()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (pl_any_want_hook(kPluginEvt_PreGUIDraw))
        services.GfxDriver->AddRenderEvent(kPluginEvt_PreGUIDraw, 0); // render stage

    clear_sprite_list();

    const bool is_3d_render = !drawstate.SoftwareRender;
    const bool draw_controls_as_textures = is_3d_render;

    // Add overlays
    auto &overs = get_overlays();
    for (auto &over : overs)
    {
        if (over.GetID() < 0)
            continue; // empty slot
        if (over.IsRoomLayer())
            continue; // not a ui layer
        if (!over.IsVisible())
            continue; // not visible
        if (over.GetOpacity() == 0)
            continue; // skip fully transparent
        const Point draw_pos = over.GetDrawPos();
        IDriverDependantBitmap *ddb = overtxs[over.GetID()].Ddb;
        add_to_sprite_list(ddb, draw_pos.X, draw_pos.Y, SpriteDrawBox(over.GetGraphicSpace(), over.GetRotation(), ddb),
                           over.GetZOrder(), overtxs[over.GetID()].DrawIndex);
    }

    // Add GUIs
    set_our_eip(35);
    if (((services.Debug.Flags & DBG_NOIFACE) == 0) && (game.DisplayedRoom >= 0))
    {
        GUI::Options.GreyOutInvWindow = game.Play.GreyOutInventory;

        set_our_eip(37);
        // Prepare and update GUI textures
        {
            for (int index = 0; index < game_def.GuiCount; ++index)
            {
                auto &gui = game.Guis[index];
                if (!gui.IsDisplayed())
                    continue; // not on screen
                if (!gui.HasChanged() && !gui.HasControlsChanged())
                    continue; // no changes: no need to update image
                if (gui.GetOpacity() == 0)
                    continue; // 100% transparent

                eip_guinum = index;
                set_our_eip(372);
                Bitmap *guibg_final = guibg[index].Bmp.get();
                const bool draw_with_controls = !draw_controls_as_textures;
                if (gui.HasChanged() || (draw_with_controls && gui.HasControlsChanged()))
                {
                    auto &gbg = guibg[index];
                    Bitmap *bmp = gbg.Bmp.release();
                    recreate_drawobj_bitmap(game, services, bmp, gbg.Ddb, gui.GetWidth(), gui.GetHeight(),
                                            gui.GetRotation());
                    gbg.Bmp.reset(bmp);
                    Bitmap *guibg_final = gbg.Bmp.get();
                    Bitmap *draw_at = guibg_final;
                    // For software drawing, if GUI requires visual transformation,
                    // then we first draw normal GUI on a helper surface, then blit
                    // that surface to the final bitmap
                    if (!is_3d_render && gui.GetRotation() != 0.f)
                    {
                        guihelpbg[index].reset(recycle_bitmap(guihelpbg[index].release(), game_def.GetColorDepth(),
                                                              gui.GetWidth(), gui.GetHeight()));
                        draw_at = guihelpbg[index].get();
                    }

                    draw_at->ResetClip();
                    draw_at->ClearTransparent();
                    if (draw_with_controls)
                        gui.DrawWithControls(draw_at);
                    else
                        gui.DrawSelf(draw_at);

                    if (draw_at != guibg_final)
                    {
                        guibg_final->ClearTransparent();
                        if (gui.GetRotation() != 0.f)
                        {
                            guibg_final->RotateBlt(draw_at, gui.GetRotation()); // clockwise, about the centre
                        }
                        else
                        {
                            guibg_final->StretchBlt(draw_at, RectWH(guibg_final->GetSize()));
                        }
                    }

                    sync_object_texture(gbg);
#if (AGS_PLATFORM_DEBUG)
                    gbg.Ddb->SetTag(String::FromFormat("GUI%d:%s", gui.GetID(), gui.GetName().GetCStr()));
#endif
                }

                set_our_eip(373);
                // Update control textures, if they have changed themselves
                if (draw_controls_as_textures && gui.HasControlsChanged())
                {
                    construct_guictrl_tex(game, gui);
                }

                set_our_eip(374);
                gui.ClearChanged();
            }
        }
        set_our_eip(38);
        // Draw the GUIs
        for (int index = 0; index < game_def.GuiCount; ++index)
        {
            GUIMain &gui = game.Guis[index];
            // Don't draw GUI if it's not on, or it's a "GUIs Turn Off When Disabled" state
            if (!GUI::IsGUIVisible(&gui))
                continue;
            if (gui.GetOpacity() == 0)
                continue; // 100% transparent

            auto *gui_ddb = guibg[index].Ddb;
            assert(gui_ddb); // Test for missing texture, might happen if not marked for update
            if (!gui_ddb)
                continue;
            if (draw_controls_as_textures)
            {
                gui_render_tex[index] = recycle_render_target(services, gui_render_tex[index], gui_ddb->GetWidth(),
                                                              gui_ddb->GetHeight(), gui_ddb->GetColorDepth(), false);
                // Render control textures onto the GUI texture
                draw_gui_controls_batch(game, services, index);
                // Replace gui bg ddb with a render target texture,
                // and push it to the sprite list instead
                gui_ddb = gui_render_tex[index];
            }
            gui_ddb->SetAlpha(gui.GetOpacity());
            gui_ddb->SetBlendMode(gui.GetBlendMode());
            gui_ddb->SetShader(shaderInstances[gui.GetShaderID()]);
            gui_ddb->SetOrigin(0.f, 0.f);
            gui_ddb->SetStretch(gui.GetWidth() * gui.GetScale().X, gui.GetHeight() * gui.GetScale().Y);
            gui_ddb->SetRotation(gui.GetRotation());
            add_to_sprite_list(gui_ddb, gui.GetX(), gui.GetY(),
                               SpriteDrawBox(gui.GetGraphicSpace(), gui.GetRotation(), gui_ddb), gui.GetZOrder(),
                               guibg[index].DrawIndex);
        }
    }

    // Move the resulting sprlist with guis and overlays to render
    draw_sprite_list();
    put_sprite_list_on_screen(false);
    set_our_eip(1099);
}

void put_sprite_list_on_screen(bool in_room)
{
    EngineServices &services = EngineServices::Current();
    for (const auto &t : thingsToDrawList)
    {
        assert(t.DDB || (t.RenderStage >= 0));
        if (t.DDB)
        {
            if (!t.DDB->IsValid())
                continue; // skip empty DDBs
            if (t.DDB->GetAlpha() == 0)
                continue; // skip completely invisible things
            // mark the image's region as dirty
            invalidate_sprite(t.AABB.Left, t.AABB.Top, t.DDB, in_room);
            // push to the graphics driver
            services.GfxDriver->DrawSprite(t.X, t.Y, t.AABB.Left, t.AABB.Top, t.DDB);
        }
        else if (t.RenderStage >= 0)
        {
            // meta entry to run the plugin hook
            services.GfxDriver->AddRenderEvent(t.RenderStage, 0);
        }
    }

    set_our_eip(1100);
}

bool GfxDriverSpriteEvtCallback(int evt, intptr_t data)
{
    if (Game::Current().DisplayedRoom < 0)
    {
        // if no room loaded, various stuff won't be initialized yet
        return false;
    }
    return (pl_run_plugin_hooks(evt, data) != 0);
}

void GfxDriverOnInitCallback(void *data)
{
    pl_run_plugin_init_gfx_hooks(EngineServices::Current().GfxDriver->GetDriverID(), data);
}

static void construct_roomview_hw(const Viewport *viewport)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    assert(viewport->GetID() < CameraDrawData.size());
    Camera *camera = viewport->GetCamera().get();
    const Rect &view_rc = viewport->GetRect();
    const Rect &cam_rc = camera->GetRect();

    // TODO: streamline this render switch, will need some modification in gfx drivers
    const bool render_room_as_texture = viewport->GetShaderID() > 0 || camera->GetShaderID() > 0;

    if (render_room_as_texture)
    {
        const SpriteTransform cam_trans(-cam_rc.Left, -cam_rc.Top, 1.f, 1.f, camera->GetRotation(),
                                        camera->GetEffectivePivot());

        auto &cam_data = CameraDrawData[viewport->GetID()];
        cam_data.CamRenderTarget = recycle_render_target(services, cam_data.CamRenderTarget, cam_rc.GetWidth(),
                                                         cam_rc.GetHeight(), game_def.GetColorDepth());
        services.GfxDriver->BeginSpriteBatch(cam_data.CamRenderTarget, Rect(), cam_trans, kFlip_None,
                                             RENDER_BATCH_ROOM_LAYER);
        services.GfxDriver->SetStageScreen(cam_rc.GetSize(), cam_rc.Left, cam_rc.Top);
        // Put all the accumulated room sprites onto the viewport texture
        put_sprite_list_on_screen(true);
        services.GfxDriver->EndSpriteBatch();

        IDriverDependantBitmap *final_cam_ddb = cam_data.CamRenderTarget;
        int final_shader = viewport->GetShaderID() > 0 ? viewport->GetShaderID() : camera->GetShaderID();

        // Optional camera post-fx, done if both viewport's and camera's shaders are set
        if (viewport->GetShaderID() > 0 && camera->GetShaderID() > 0)
        {
            cam_data.ViewRenderTarget = recycle_render_target(services, cam_data.ViewRenderTarget, cam_rc.GetWidth(),
                                                              cam_rc.GetHeight(), game_def.GetColorDepth());
            services.GfxDriver->BeginSpriteBatch(cam_data.ViewRenderTarget, Rect(), SpriteTransform(), kFlip_None,
                                                 RENDER_BATCH_ROOM_LAYER);
            cam_data.CamRenderTarget->SetStretch(cam_rc.GetWidth(), cam_rc.GetHeight());
            cam_data.CamRenderTarget->SetShader(shaderInstances[camera->GetShaderID()]);
            services.GfxDriver->DrawSprite(0, 0, cam_data.CamRenderTarget);
            services.GfxDriver->EndSpriteBatch();

            final_cam_ddb = cam_data.ViewRenderTarget;
        }

        // Now render the camera texture itself, scaling to the viewport size,
        // and using final shader (either viewport's or camera's, depending on which shaders are set).
        final_cam_ddb->SetStretch(view_rc.GetWidth(), view_rc.GetHeight());
        final_cam_ddb->SetShader(shaderInstances[final_shader]);
        services.GfxDriver->DrawSprite(view_rc.Left, view_rc.Top, final_cam_ddb);
    }
    else
    {
        const float view_sx = (float)view_rc.GetWidth() / (float)cam_rc.GetWidth();
        const float view_sy = (float)view_rc.GetHeight() / (float)cam_rc.GetHeight();
        const SpriteTransform view_trans(view_rc.Left, view_rc.Top, 1.f, 1.f);
        const SpriteTransform cam_trans(-cam_rc.Left, -cam_rc.Top, view_sx, view_sy, camera->GetRotation(),
                                        camera->GetEffectivePivot());

        services.GfxDriver->BeginSpriteBatch(view_rc, view_trans, RENDER_BATCH_ROOM_LAYER);
        services.GfxDriver->BeginSpriteBatch(Rect(), cam_trans, cam_rc.GetSize());
        services.GfxDriver->SetStageScreen(cam_rc.GetSize(), cam_rc.Left, cam_rc.Top);
        put_sprite_list_on_screen(true);
        services.GfxDriver->EndSpriteBatch();
        services.GfxDriver->EndSpriteBatch();
    }
}

static void construct_roomview_sw(const Viewport *viewport)
{
    EngineServices &services = EngineServices::Current();
    assert(viewport->GetID() < CameraDrawData.size());
    Camera *camera = viewport->GetCamera().get();
    const Rect &view_rc = viewport->GetRect();
    const Rect &cam_rc = camera->GetRect();

    const Rect view_p = view_rc;
    const float view_sx = (float)view_rc.GetWidth() / (float)cam_rc.GetWidth();
    const float view_sy = (float)view_rc.GetHeight() / (float)cam_rc.GetHeight();
    const SpriteTransform view_trans(view_rc.Left, view_rc.Top, view_sx, view_sy);
    const SpriteTransform cam_trans(-cam_rc.Left, -cam_rc.Top, 1.f, 1.f, camera->GetRotation(),
                                    Point(cam_rc.GetWidth() / 2, cam_rc.GetHeight() / 2));

    // For software renderer - combine viewport and camera in one batch,
    // due to how the room drawing is implemented currently in the software mode.
    // TODO: review this later?
    services.GfxDriver->BeginSpriteBatch(view_p, view_trans, RENDER_BATCH_ROOM_LAYER);

    if (CameraDrawData[viewport->GetID()].Frame == nullptr && CameraDrawData[viewport->GetID()].IsOverlap)
    { // room background is prepended to the sprite stack
        // TODO: here's why we have blit whole piece of background now:
        // if we draw directly to the virtual screen overlapping another
        // viewport, then we'd have to also mark and repaint every our
        // region located directly over their dirty regions. That would
        // require to update regions up the stack, converting their
        // coordinates (cam1 -> screen -> cam2).
        // It's not clear whether this is worth the effort, but if it is,
        // then we'd need to optimise view/cam data first.
        services.GfxDriver->BeginSpriteBatch(Rect(), cam_trans);
        services.GfxDriver->DrawSprite(0, 0, roomBackgroundBmp);
    }
    else
    { // room background is drawn by dirty rects system
        PBitmap bg_surface = draw_room_background(viewport);
        services.GfxDriver->BeginSpriteBatch(Rect(), cam_trans, kFlip_None, bg_surface);
    }
    put_sprite_list_on_screen(true);
    services.GfxDriver->EndSpriteBatch();
    services.GfxDriver->EndSpriteBatch();
}

// Schedule room rendering: background, objects, characters
static void construct_room_view()
{
    Game &game = Game::Current();
    draw_preroom_background();
    prepare_room_sprites();
    // reset the Baselines Changed flag now that we've drawn stuff
    Room::Current().WalkBehindBaselinesChanged = false;

    for (const auto &viewport : game.Viewports.GetRoomViewportsZOrdered())
    {
        if (!viewport->IsVisible())
            continue;
        if (!viewport->GetCamera())
            continue;

        if (drawstate.FullFrameRedraw)
        {
            construct_roomview_hw(viewport.get());
        }
        else
        {
            construct_roomview_sw(viewport.get());
        }
    }

    clear_draw_list();
}

static void construct_ui_view()
{
    EngineServices &services = EngineServices::Current();
    services.GfxDriver->BeginSpriteBatch(Game::Current().Viewports.GetUIViewport(), SpriteTransform(),
                                         RENDER_BATCH_UI_LAYER);
    draw_gui_and_overlays();
    services.GfxDriver->EndSpriteBatch();
    clear_draw_list();
}

// Prepares overlay textures;
// but does not put them on screen yet - that's done in respective construct_*_view functions
static void construct_overlays()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    Room &room = Room::Current();
    const bool is_software_mode = drawstate.SoftwareRender;
    const bool crop_walkbehinds = (drawstate.WalkBehindMethod == DrawOverCharSprite);

    auto &overs = get_overlays();
    if (overtxs.size() < overs.size())
    {
        overtxs.resize(overs.size());
        if (is_software_mode)
            overcache.resize(overs.size(), Point(INT32_MIN, INT32_MIN));
    }

    // TODO: an iterator that goes over only valid elements
    for (size_t i = 0; i < overs.size(); ++i)
    {
        if (overs.IsFree(i))
            continue; // empty slot
        auto &over = overs[i];
        if (!over.IsVisible())
            continue; // not visible
        if (over.GetOpacity() == 0)
            continue; // skip fully transparent

        auto &overtx = overtxs[i];
        bool has_changed = over.HasChanged();
        over.UpdateGraphicSpace(services);
        // If walk behinds are drawn over the cached object sprite, then check if positions were updated
        if (crop_walkbehinds && over.IsRoomLayer())
        {
            const Point draw_pos = over.GetGraphicSpace().TopLeft();
            has_changed |= (draw_pos.X != overcache[i].X || draw_pos.Y != overcache[i].Y);
            overcache[i].X = draw_pos.X;
            overcache[i].Y = draw_pos.Y;
        }

        // Test if must recache the unloaded sprite in software mode
        has_changed |= (is_software_mode && services.Sprites.IsAssetUnloaded(over.GetSpriteNum()));

        if (has_changed || overtx.IsChangeNotified())
        {
            overtx.SpriteID = over.GetSpriteNum();
            // For software mode - prepare transformed bitmap if necessary;
            // for hardware-accelerated - use the sprite ID if possible, to avoid redundant sprite load
            // TODO: find a way to unify this code with the character & object ObjTexture preparation;
            // they use practically same approach, except of different fields cache.
            Bitmap *use_bmp = nullptr;
            if (is_software_mode)
            {
                use_bmp = transform_sprite(game, over.GetImage(services), overtx.Bmp, overtx.TempBmp,
                                           over.GetScaledSize(), over.GetRotation(), over.GetFlip());
                if (crop_walkbehinds && over.IsRoomLayer())
                {
                    auto &use_cache = overtx.Bmp;
                    if (use_bmp != use_cache.get())
                    {
                        recycle_bitmap(use_cache, use_bmp->GetColorDepth(), use_bmp->GetWidth(), use_bmp->GetHeight(),
                                       true);
                        use_cache->Blit(use_bmp);
                    }
                    const Point draw_pos =
                        SpriteDrawBox(over.GetGraphicSpace(), over.GetRotation(), use_cache->GetSize()).GetLT();
                    walkbehinds_cropout(room, use_cache.get(), draw_pos.X, draw_pos.Y, over.GetZOrder());
                    use_bmp = use_cache.get();
                }
                if (over.HasLightLevel() || over.HasTint())
                {
                    apply_tint_or_light(game, overtx, over.GetTintLight() * over.HasLightLevel(), over.GetTintLevel(),
                                        over.GetTintR(), over.GetTintG(), over.GetTintB(), over.GetTintLight(),
                                        use_bmp->GetColorDepth(), use_bmp);
                }
            }

            sync_object_texture(overtx);
#if (AGS_PLATFORM_DEBUG)
            overtx.Ddb->SetTag(String::FromFormat("OVER%d", over.GetID()));
#endif
            over.ClearChanged();
        }

        assert(overtx.Ddb); // Test for missing texture, might happen if not marked for update
        if (!overtx.Ddb)
            continue;
        overtx.Ddb->SetOrigin(over.GetSpriteAnchor().X, over.GetSpriteAnchor().Y);
        overtx.Ddb->SetStretch(over.GetScaledWidth(), over.GetScaledHeight());
        overtx.Ddb->SetFlip(over.GetFlip());
        overtx.Ddb->SetRotation(over.GetRotation());
        const auto pivot = over.GetEffectivePivot();
        overtx.Ddb->SetPivot(pivot.X, pivot.Y);
        overtx.Ddb->SetAlpha(over.GetOpacity());
        overtx.Ddb->SetBlendMode(over.GetBlendMode());
        overtx.Ddb->SetShader(shaderInstances[over.GetShaderID()]);
        apply_tint_or_light_ddb(overtx, over.GetTintLight() * over.HasLightLevel(), over.GetTintLevel(),
                                over.GetTintR(), over.GetTintG(), over.GetTintB(), over.GetTintLight());
    }
}

void construct_game_scene(bool full_redraw)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    set_our_eip(3);

    // React to changes to viewports and cameras (possibly from script) just before the render
    game.Viewports.UpdateViewports();

    services.GfxDriver->RenderSpritesAtScreenResolution(services.Config.RenderAtScreenRes);

    pl_run_plugin_hooks(kPluginEvt_PreRender, 0);

    // Possible reasons to invalidate whole screen for the software renderer
    if (full_redraw || game.Play.ScreenTint > 0 || game.Play.ShakeScreenLength > 0)
        invalidate_screen();

    // Overlays may be both in rooms and ui layer, prepare their textures beforehand
    construct_overlays();

    // Begin with the parent scene node, defining global offset and flip
    services.GfxDriver->BeginSpriteBatch(game.Viewports.GetMainViewport(),
                                         game.Viewports.GetGlobalTransform(drawstate.FullFrameRedraw),
                                         (GraphicFlip)game.Play.ScreenFlip);

    // Stage: room viewports
    if (!services.Screen.IsFadedOut && game.Play.CompleteOverlayID == 0)
    {
        if (game.DisplayedRoom >= 0)
        {
            construct_room_view();
        }
        else if (!drawstate.FullFrameRedraw)
        {
            // black it out so we don't get cursor trails
            // TODO: this is possible to do with dirty rects system now too (it can paint black rects outside of room viewport)
            services.GfxDriver->GetMemoryBackBuffer()->Fill(0);
        }
    }

    set_our_eip(4);

    // Stage: UI overlay
    if (!services.Screen.IsFadedOut)
    {
        construct_ui_view();
    }

    // End the parent scene node
    services.GfxDriver->EndSpriteBatch();

    services.GfxDriver->SetScreenShader(shaderInstances[game.Play.GetScreenShaderID()]);
}

void construct_game_screen_overlay(bool draw_cursor)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    services.GfxDriver->BeginSpriteBatch(game.Viewports.GetMainViewport(),
                                         game.Viewports.GetGlobalTransform(drawstate.FullFrameRedraw),
                                         (GraphicFlip)game.Play.ScreenFlip);
    if (pl_any_want_hook(kPluginEvt_PostScreenDraw))
    {
        services.GfxDriver->AddRenderEvent(kPluginEvt_PostScreenDraw, 0);
    }

    // Mouse cursor
    if ((!services.Screen.IsFadedOut) && draw_cursor && game.Play.ShouldDrawMouseCursor())
    {
        if (game.Cursor.GState.HasChanged() || cursor_tx.IsChangeNotified() ||
            // Test if must recache the unloaded sprite in software mode
            (drawstate.SoftwareRender && (game.Cursor.GState.GetSpriteNum() >= 0) &&
             services.Sprites.IsAssetUnloaded(game.Cursor.GState.GetSpriteNum())))
        {
            cursor_tx.SpriteID = game.Cursor.GState.GetSpriteNum();
            if (cursor_tx.SpriteID != UINT32_MAX)
                sync_object_texture(cursor_tx);
            else
                cursor_tx.Ddb = recycle_ddb_bitmap(cursor_tx.Ddb, game.Cursor.GState.GetImage());
            game.Cursor.GState.ClearChanged();
        }

        assert(cursor_tx.Ddb); // Test for missing texture, might happen if not marked for update
        if (cursor_tx.Ddb)
        {
            cursor_tx.Ddb->SetShader(shaderInstances[game.Play.GetCursorShaderID()]);

            // Exclusive sub-batch for mouse cursor, to let filter it out (see RENDER_SHOT_SKIP_ON_FADE)
            services.GfxDriver->BeginSpriteBatch(Rect(), SpriteTransform(), kFlip_None, nullptr,
                                                 RENDER_BATCH_MOUSE_CURSOR);
            services.GfxDriver->DrawSprite(services.Input.MouseX - game.Cursor.HotX,
                                           services.Input.MouseY - game.Cursor.HotY, cursor_tx.Ddb);
            invalidate_sprite(services.Input.MouseX - game.Cursor.HotX, services.Input.MouseY - game.Cursor.HotY,
                              cursor_tx.Ddb, false);
            services.GfxDriver->EndSpriteBatch();
        }
    }

    // Full screen tint fx, covers everything except for fade fx(?) and engine overlay
    if ((game.Play.ScreenTint >= 1) && (!services.Screen.IsFadedOut))
        services.GfxDriver->SetScreenTint(game.Play.ScreenTint & 0xff, (game.Play.ScreenTint >> 8) & 0xff,
                                          (game.Play.ScreenTint >> 16) & 0xff);
    services.GfxDriver->EndSpriteBatch();

    // For hardware-accelerated renderers: legacy letterbox and global screen fade effect
    if (drawstate.FullFrameRedraw)
    {
        services.GfxDriver->BeginSpriteBatch(game.Viewports.GetMainViewport(), SpriteTransform());
        // Stage: legacy letterbox mode borders
        if (!services.Screen.IsFadedOut)
            render_black_borders();
        // Stage: full screen fade fx
        if (services.Screen.IsFadedOut)
            services.GfxDriver->SetScreenFade(game.Play.FadeColorRed, game.Play.FadeColorGreen,
                                              game.Play.FadeColorBlue);
        services.GfxDriver->EndSpriteBatch();
    }
}

void construct_engine_overlay()
{
    EngineServices &services = EngineServices::Current();
    const Rect &viewport = RectWH(Game::Current().Def().GetGameRes());
    services.GfxDriver->BeginSpriteBatch(viewport, SpriteTransform(), kFlip_None, nullptr, RENDER_BATCH_ENGINE_OVERLAY);

    if (services.Debug.DisplayFps != kFPS_Hide)
        draw_fps(viewport);

    services.GfxDriver->EndSpriteBatch();
}

void update_shakescreen()
{
    Game &game = Game::Current();
    // TODO: unify blocking and non-blocking shake update
    game.Play.ShakeScreenOffsetY = 0;
    if (game.Play.ShakeScreenLength > 0)
    {
        if ((get_loop_counter() % game.Play.ShakeScreenDelay) < (game.Play.ShakeScreenDelay / 2))
            game.Play.ShakeScreenOffsetY = game.Play.ShakeScreenAmount;
    }
}

RoomAreaMask get_room_mask_debugmode()
{
    return debugRoomMask;
}

void debug_draw_room_mask(RoomAreaMask mask)
{
    Room &room = Room::Current();
    debugRoomMask = mask;
    if (mask == kRoomAreaNone)
        return;

    Bitmap *bmp;
    switch (mask)
    {
    case kRoomAreaHotspot: bmp = room.HotspotMask.get(); break;
    case kRoomAreaWalkBehind: bmp = room.WalkBehindMask.get(); break;
    case kRoomAreaWalkable: bmp = prepare_walkable_areas(-1); break;
    case kRoomAreaRegion: bmp = room.RegionMask.get(); break;
    default: return;
    }

    const int fin_width = room.Width;
    const int fin_height = room.Height;
    // Software mode scaling
    // note we don't use transparency in software mode - may be slow in hi-res games
    if (drawstate.SoftwareRender && (mask != kRoomAreaWalkBehind) && (bmp->GetSize() != Size(fin_width, fin_height)))
    {
        recycle_bitmap(debugRoomMaskObj.Bmp, bmp->GetColorDepth(), fin_width, fin_height);
        debugRoomMaskObj.Bmp->StretchBlt(bmp, RectWH(debugRoomMaskObj.Bmp->GetSize()));
        bmp = debugRoomMaskObj.Bmp.get();
    }

    debugRoomMaskObj.Ddb = recycle_ddb_bitmap(debugRoomMaskObj.Ddb, bmp, true /*opaque*/);
    debugRoomMaskObj.Ddb->SetAlpha(150);
    debugRoomMaskObj.Ddb->SetStretch(fin_width, fin_height);
}

void debug_draw_movelist(int charnum)
{
    debugMoveListChar = charnum;
}

void update_room_debug()
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Room &room = Room::Current();
    if (debugRoomMask == kRoomAreaWalkable)
    {
        debug_draw_room_mask(debugRoomMask);
    }
    if (debugMoveListChar >= 0)
    {
        const int mult = drawstate.SoftwareRender ? 1 : room.MaskResolution;
        const int fin_width = room.Width;
        const int fin_height = room.Height;
        if (drawstate.SoftwareRender)
            recycle_bitmap(debugMoveListObj.Bmp, game_def.GetColorDepth(), fin_width, fin_height, true);
        else
            recycle_bitmap(debugMoveListObj.Bmp, game_def.GetColorDepth(), room.WalkAreaMask->GetWidth(),
                           room.WalkAreaMask->GetHeight(), true);

        if (game.Characters[debugMoveListChar].IsMoving())
        {
            int mlsnum = game.Characters[debugMoveListChar].get_movelist_id();
            const MoveList &cmls = *get_movelist(game, mlsnum);
            for (uint32_t i = 0; i < cmls.GetNumStages() - 1; i++)
            {
                int srcx = cmls.GetStagePos(i).X;
                int srcy = cmls.GetStagePos(i).Y;
                int targetx = cmls.GetStagePos(i + 1).X;
                int targety = cmls.GetStagePos(i + 1).Y;
                debugMoveListObj.Bmp->DrawLine(Line(srcx / mult, srcy / mult, targetx / mult, targety / mult),
                                               GUI::GetStandardColorForBitmap(i + 1));
            }
        }
        sync_object_texture(debugMoveListObj);
        debugMoveListObj.Ddb->SetAlpha(150);
        debugMoveListObj.Ddb->SetStretch(fin_width, fin_height);
    }
}

void render_graphics(IDriverDependantBitmap *extra_bitmap, int extra_x, int extra_y)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    Room &room = Room::Current();
    // Don't render if skipping cutscene
    if (game.Play.FastForward)
        return;
    // Don't render if we've just entered new room and are before fade-in
    if (game.RoomChange.InNewRoom != kEnterRoom_None)
        return;

    // TODO: find out if it's okay to move shake to update function
    update_shakescreen();

    // Disable spritecache's auto disposal for the duration of render;
    // this prevents sprites getting deleted while they are part of the draw lists.
    services.Sprites.EnableAutoFreeMem(false);

    // A frame that the graphics driver did not draw, as it made its device again, is made and drawn once more with
    // new textures (a screenshot of this frame would read an empty screen); a plugin's PreRender hook runs twice then
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        services.GfxDriver->ClearDrawLists();
        construct_game_scene(false);
        set_our_eip(5);
        // TODO: extra_bitmap is a hack, used to place an additional gui element
        // on top of the screen. Normally this should be a part of the game UI stage.
        if (extra_bitmap != nullptr)
        {
            services.GfxDriver->BeginSpriteBatch(game.Viewports.GetMainViewport(),
                                                 game.Viewports.GetGlobalTransform(drawstate.FullFrameRedraw),
                                                 (GraphicFlip)game.Play.ScreenFlip);
            invalidate_sprite(extra_x, extra_y, extra_bitmap, false);
            services.GfxDriver->DrawSprite(extra_x, extra_y, extra_bitmap);
            services.GfxDriver->EndSpriteBatch();
        }
        construct_game_screen_overlay(!services.Screen.InRoomTransition);
        if (render_to_screen())
            break;
    }

    services.Sprites.EnableAutoFreeMem(true);

    if (!services.Screen.IsFadedOut)
    {
        // always update the palette, regardless of whether the plugin
        // vetos the screen update
        if (room.BgJustChanged)
        {
            setpal();
            room.BgJustChanged = 0;
        }
    }
}

void CyclePalette(int strt, int eend)
{
    Game &game = Game::Current();
    // Any non-8-bit game must invalidate screen since the palette changes
    // the effect of the drawing operations
    // FIXME: this is likely wrong, it should also/instead test the graphic driver capabilities?
    if (game.Def().BytesPerPixel > 1)
        invalidate_screen();

    if ((strt < 0) || (strt > 255) || (eend < 0) || (eend > 255))
        quit("!CyclePalette: start and end must be 0-255");

    if (eend > strt)
    {
        // forwards
        PaletteOp::Rotate(game.Palette, strt, eend, true);
        set_palette_range(game.Palette, strt, eend, 0);
    }
    else
    {
        // backwards
        PaletteOp::Rotate(game.Palette, eend, strt, false);
        set_palette_range(game.Palette, eend, strt, 0);
    }
}
void SetPalRGB(int inndx, int rr, int gg, int bb)
{
    Game &game = Game::Current();
    if (game.Def().BytesPerPixel > 1)
        invalidate_screen();

    PaletteOp::SetRGB(game.Palette, inndx, rr, gg, bb);
    set_palette_range(game.Palette, inndx, inndx, 0);
}

void UpdatePalette()
{
    Game &game = Game::Current();
    if (game.Def().BytesPerPixel > 1)
        invalidate_screen();

    if (!game.Play.FastForward)
        setpal();
}
