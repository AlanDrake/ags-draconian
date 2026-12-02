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
// GraphicSpace class defines an arbitrary object's position in 2D space.
//
// TODO: it seems like this class should be a part of the runtime engine,
// and not Common library. The only reason it's in Common atm is because
// its used in GUI classes. But they in turn should be separated into
// "data" structs and runtime classes.
//
//=============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <vector>

#include "gfx/gfx_def.h"
#include "util/geometry.h"
#include "util/matrix.h"

namespace AGS
{
namespace Common
{

// The texel of a sprite src_len texels long that a relative origin [0;1] picks on one axis, as an
// index in the image as drawn (flipped or not): (src_len - 1) * origin, rounded by the rule.
// kOriginRule_Classic rounds half up, whatever the flip. kOriginRule_MirrorAround rounds half down,
// and a flipped sprite picks the mirror of the texel that the mirrored origin picks, so that an
// image and its mirror turn around the same texel of the image.
inline int GetSpriteOriginTexel(int src_len, float origin, bool flipped, SpriteOriginRule rule)
{
    const float last = static_cast<float>(src_len - 1);
    if (rule == kOriginRule_Classic)
        return static_cast<int>(std::roundf(last * origin));
    const auto round_half_down = [](float v) { return static_cast<int>(std::ceil(v - 0.5f)); };
    if (!flipped)
        return round_half_down(last * origin);
    return (src_len - 1) - round_half_down(last * (1.f - origin));
}

// The first edge (left or top) on one axis of the quad of a sprite src_len texels long, drawn at the
// scale scale_num / scale_den with its origin at pixel pos; the quad is src_len * scale long.
// The origin texel (GetSpriteOriginTexel) covers pixel pos and grows with the scale away from the
// origin's side: an origin of 0 grows towards the end, 1 towards the start, 0.5 both ways. Sprites
// of every size then map the pixels around pos to the same texels relative to the origin texel, so
// animation frames of different sizes do not drift against each other when scaled.
// If that would put texel edges on pixel centres, where the GPU's rounding picks the pixel, the
// quad moves by half the step of the edges' grid (1 / 2den for the reduced ratio), towards keeping
// the origin texel over pixel pos.
inline float GetSpriteQuadEdge(int pos, int src_len, int scale_num, int scale_den, float origin, bool flipped,
                               SpriteOriginRule rule)
{
    const int den = scale_den / std::gcd(scale_num, scale_den);
    const float scale = static_cast<float>(scale_num) / static_cast<float>(scale_den);
    float phase = (1.f - scale) * origin;
    const float grid = (phase - 0.5f) * static_cast<float>(den);
    if (std::fabs(grid - std::round(grid)) < 1e-3f)
    {
        const float step = 0.5f / static_cast<float>(den);
        const auto covers_pos = [scale](float at) { return (at <= 0.5f) && (0.5f < at + scale); };
        phase = (covers_pos(phase + step) || !covers_pos(phase - step)) ? phase + step : phase - step;
    }
    return static_cast<float>(pos) + phase -
           static_cast<float>(GetSpriteOriginTexel(src_len, origin, flipped, rule)) * scale;
}

// GraphicSpace provides information about object's graphic location and basic shape on screen;
// this may be used for positioning when drawing, or e.g. hit and collision detection.
// GraphicSpace's 0,0 local coordinates do not correspond to the object's ORIGIN,
// but to the object's sprite's left-top corner.
//
// FIXME: there's an annoying inconsistency, where GS requires "origin" to be the pure
// object position without "graphical offsets", because it's used for interaction hit-tests,
// while IGraphicsDriver::DrawSprite (and other related helper functions) require "origin"
// to include graphical offsets (and scaled too). Revise this and find a way to keep
// all things clear and together in GraphicSpace, avoid separate graphical origin recalculations
// elsewhere and only read prepared GS members.
class GraphicSpace
{
public:
    GraphicSpace() {}
    // ox,oy    - position of the object's origin in world coordinates
    // origin   - object's origin, a relation of sprite to the object's pos [0;1]
    // src_size - source sprite size in local object's coordinates
    // dst_size - final scale of the source size
    // g_aabb   - graphical rectangle in local object's coordinates,
    //          defined as *relative* to the source sprite position;
    //          this is used to separate additional offsets for the object gfx,
    //          in case its image exceeds the "logical" rectangle.
    // rot      - rotation, clockwise, in degrees
    // pivot    - pivot of rotation, in *relative* position (center is default)
    // pivot_off - extra pivot offset, in local coordinates (zero is default)
    // rule, flip - which texel the origin puts on the position (GetSpriteOriginTexel), as the
    //          renderers draw the sprite; the flip only matters to kOriginRule_MirrorAround
    GraphicSpace(const int ox, const int oy, const Pointf &origin, const Size &src_size, const Size &dst_size,
                 const Rect &g_aabb, const float rot, const Pointf pivot = Pointf(.5f, .5f),
                 const Point pivot_off = Point(), const SpriteOriginRule rule = kOriginRule_Classic,
                 const GraphicFlip flip = kFlip_None)
    {
        const int src_w = src_size.Width;
        const int src_h = src_size.Height;
        const float sx = src_w != 0 ? static_cast<float>(dst_size.Width) / src_w : 1.f;
        const float sy = src_h != 0 ? static_cast<float>(dst_size.Height) / src_h : 1.f;
        Init(ox, oy, origin, src_size, dst_size, g_aabb, sx, sy, rot, pivot, pivot_off, rule, flip);
    }

    // ox,oy    - position of the object's origin in world coordinates
    // origin   - object's origin, a relation of sprite to the object's pos [0;1]
    // src_size - source sprite size in local object's coordinates
    // g_aabb   - graphical rectangle in local object's coordinates;
    //          this is used to separate additional offsets for the object gfx,
    //          in case its image exceeds the "logical" rectangle.
    // sx,sy    - scaling factors (along x and y axes)
    // rot      - rotation, clockwise, in degrees
    // pivot    - pivot of rotation, in *relative* position (center is default)
    // pivot_off - extra pivot offset, in local coordinates (zero is default)
    GraphicSpace(const int ox, const int oy, const Pointf &origin, const Size &src_size, const Rect &g_aabb,
                 const float sx, const float sy, const float rot, const Pointf pivot = Pointf(.5f, .5f),
                 const Point pivot_off = Point())
    {
        Init(ox, oy, origin, src_size,
             Size(static_cast<int>(src_size.Width * sx), static_cast<int>(src_size.Height * sy)), g_aabb, sx, sy, rot,
             pivot, pivot_off, kOriginRule_Classic, kFlip_None);
    }

    // Get position of the top-left corner of this object in the world coordinates;
    // useful when you need to know a position of already transformed sprites.
    inline Point TopLeft() const { return _AABB.GetLT(); }
    // Get axis-aligned bounding box, in the world coordinates
    inline const Rect &AABB() const { return _AABB; }

    // Where the software renderer puts the left-top of the graphic turned about its centre into an image of
    // image_size (Bitmap::RotateBlt), so that its centre lands where the hardware renderers put the centre: they
    // turn the unturned graphic about pivot, relative to the graphic as their IDriverDependantBitmap::SetPivot
    // takes it, and mirrored on a flipped axis. The AABB's corner is not that place: it bounds the corner
    // pixels, not the turned image, and the image drawn there moved by up to two pixels as it turned.
    Point TurnedImagePos(const Size &image_size, const Pointf &pivot = Pointf(.5f, .5f)) const
    {
        const float px = (_flip & kFlip_Horizontal) ? 1.f - pivot.X : pivot.X;
        const float py = (_flip & kFlip_Vertical) ? 1.f - pivot.Y : pivot.Y;
        const double rad = Math::DegreesToRadians(_rotation);
        const double c = std::cos(rad), s = std::sin(rad);
        const double pivot_x = _graphicLeft + _graphicWidth * px;
        const double pivot_y = _graphicTop + _graphicHeight * py;
        // the centre, relative to the pivot, turned clockwise (the Y axis points down)
        const double dx = _graphicWidth * (0.5 - px), dy = _graphicHeight * (0.5 - py);
        const double centre_x = pivot_x + c * dx - s * dy;
        const double centre_y = pivot_y + s * dx + c * dy;
        return Point(static_cast<int>(std::floor(centre_x - image_size.Width / 2.0 + 0.5)),
                     static_cast<int>(std::floor(centre_y - image_size.Height / 2.0 + 0.5)));
    }

    // Converts world coordinate into local object space
    inline Point WorldToLocal(int x, int y) const
    {
        glm::vec4 v = W2LTransform * glmex::vec4(static_cast<float>(x), static_cast<float>(y));
        return Point(static_cast<int>(v.x), static_cast<int>(v.y)); // TODO: better rounding
    }

    // Converts local object coordinates into world space
    inline Point LocalToWorld(int x, int y) const
    {
        glm::vec4 v = L2WTransform * glmex::vec4(static_cast<float>(x), static_cast<float>(y));
        return Point(static_cast<int>(v.x), static_cast<int>(v.y)); // TODO: better rounding
    }

    // Fills a std::vector with 4 corner positions of AABB, in the clockwise order
    inline void GetAABBPoints(std::vector<Point> &points) const
    {
        points.resize(4);
        points[0] = _AABB.GetLT();
        points[1] = _AABB.GetRT();
        points[2] = _AABB.GetRB();
        points[3] = _AABB.GetLB();
    }

    // Fills a std::vector with 4 corner positions of the transformed object,
    // in world coordinates, in the clockwise order.
    // NOTE: GraphicSpace does not store object size, only transform, so we have to pass size as a argument
    inline void GetTransformedCorners(std::vector<Point> &points, const Size &obj_size) const
    {
        points.resize(4);
        points[0] = LocalToWorld(0, 0);
        points[1] = LocalToWorld(obj_size.Width - 1, 0);
        points[2] = LocalToWorld(obj_size.Width - 1, obj_size.Height - 1);
        points[3] = LocalToWorld(0, obj_size.Height - 1);
    }

private:
    void Init(const int ox, const int oy, const Pointf &origin, const Size &src_size, const Size &dst_size,
              const Rect &g_aabb, const float sx, const float sy, const float rot, const Pointf pivot,
              const Point pivot_off, const SpriteOriginRule rule, const GraphicFlip flip)
    {
        // the corner below lands where the classic rule puts it; move it to the texel that the
        // renderers put on the origin with this rule (GetSpriteOriginTexel), which may be the other one
        const int dst_w = std::abs(dst_size.Width);
        const int dst_h = std::abs(dst_size.Height);
        const int off_x = GetSpriteOriginTexel(dst_w, origin.X, false, kOriginRule_Classic) -
                          GetSpriteOriginTexel(dst_w, origin.X, (flip & kFlip_Horizontal) != 0, rule);
        const int off_y = GetSpriteOriginTexel(dst_h, origin.Y, false, kOriginRule_Classic) -
                          GetSpriteOriginTexel(dst_h, origin.Y, (flip & kFlip_Vertical) != 0, rule);
        const float world_x = static_cast<float>(ox) - (dst_w - 1) * origin.X + off_x;
        const float world_y = static_cast<float>(oy) - (dst_h - 1) * origin.Y + off_y;
        const float sx_inv = std::fabs(sx) < std::numeric_limits<float>::epsilon() ? 0.f : 1.f / sx;
        const float sy_inv = std::fabs(sy) < std::numeric_limits<float>::epsilon() ? 0.f : 1.f / sy;
        // Pivot is relative to the local coordinate center;
        // here is calculated in coordinates of the *destination* rectangle (post-scaling)
        const float pivotx = (dst_size.Width) * pivot.X + pivot_off.X * sx;
        const float pivoty = (dst_size.Height) * pivot.Y + pivot_off.Y * sy;
        // World->local transform
        W2LTransform = glmex::make_inv_transform2d(-world_x, -world_y, sx_inv, sy_inv,
                                                   static_cast<float>(-Math::DegreesToRadians(rot)), pivotx, pivoty);
        // Local->world transform + AABB
        L2WTransform = glmex::make_transform2d(world_x, world_y, sx, sy,
                                               static_cast<float>(Math::DegreesToRadians(rot)), -pivotx, -pivoty);
        // Make the graphical AABB (note: have to translate to the local coord center first)
        //const Rect local_g_aabb = Rect::MoveBy(g_aabb, -local_srcx, -local_srcy);
        _AABB = glmex::full_transform(g_aabb, L2WTransform);
        // the unturned graphic where the renderers draw it: the origin texel on the position
        // (BaseDDB::GetQuad); world_x above is that position less (dst_w - 1) * origin, unrounded
        _graphicLeft =
            ox - GetSpriteOriginTexel(dst_w, origin.X, (flip & kFlip_Horizontal) != 0, rule) + g_aabb.Left * sx;
        _graphicTop = oy - GetSpriteOriginTexel(dst_h, origin.Y, (flip & kFlip_Vertical) != 0, rule) + g_aabb.Top * sy;
        _graphicWidth = g_aabb.GetWidth() * sx;
        _graphicHeight = g_aabb.GetHeight() * sy;
        _rotation = rot;
        _flip = flip;
    }

    glm::mat4 W2LTransform = glm::mat4(1.0); // transform from world to local space
    glm::mat4 L2WTransform = glm::mat4(1.0); // transform from local to world space
    Rect _AABB;                              // axis-aligned bounding box
    // the unturned graphic (g_aabb), as the renderers place it, and its turn: TurnedImagePos
    float _graphicLeft = 0.f, _graphicTop = 0.f, _graphicWidth = 0.f, _graphicHeight = 0.f;
    float _rotation = 0.f;
    GraphicFlip _flip = kFlip_None;
};

} // namespace Common
} // namespace AGS
