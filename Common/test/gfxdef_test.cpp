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
#include <cmath>
#include <map>
#include <memory>
#include <string>

#include "gfx/bitmap.h"
#include "gfx/gfx_def.h"
#include "gfx/graphicspace.h"
#include "gtest/gtest.h"
#include "util/geometry.h"

using namespace AGS::Common;

namespace
{

const float kOrigins[] = {0.f, 0.5f, 1.f};
const int kZooms[] = {50, 60, 73, 75, 85, 100, 125, 150, 200, 300}; // percents
const int kPos = 100;                                               // the sprite's position on the axis

// Samples one axis of a sprite as a GPU does with nearest filtering: for each pixel whose centre lies in the
// quad, the texel of the original image (flipped back); counts the pixel centres within 1e-3 of a texel edge.
// Uses the rule of characters and room objects, the sprites drawn at an exact zoom
std::map<int, int> SampleSprite(int src_len, int zoom, float origin, bool flipped, int &centres_on_edges)
{
    const float edge = GetSpriteQuadEdge(kPos, src_len, zoom, 100, origin, flipped, kOriginRule_MirrorAround);
    const double scale = zoom / 100.0;
    std::map<int, int> texels;
    centres_on_edges = 0;
    for (int px = static_cast<int>(std::floor(edge)) - 1; px <= edge + src_len * scale + 1; ++px)
    {
        const double u = (px + 0.5 - edge) / scale;
        if (std::fabs(u - std::round(u)) < 1e-3 && u > -1e-3 && u < src_len + 1e-3)
            ++centres_on_edges;
        if (u < 0.0 || u >= src_len)
            continue;
        const int t = static_cast<int>(std::floor(u));
        texels[px] = flipped ? (src_len - 1 - t) : t;
    }
    return texels;
}

// The origin texel as an index into the original image
int OriginTexel(int src_len, float origin, bool flipped)
{
    const int t = GetSpriteOriginTexel(src_len, origin, flipped, kOriginRule_MirrorAround);
    return flipped ? (src_len - 1 - t) : t;
}

} // namespace

// Unscaled, sprites land where the engine has always put them (the origin rounded half up, the same quad flipped
// or not); with kOriginRule_MirrorAround, an unflipped one whose origin falls between two texels takes the first
TEST(SpritePlacement, UnscaledAsBefore)
{
    for (int len = 1; len <= 64; ++len)
    {
        for (float origin : {0.f, 0.25f, 0.5f, 1.f})
        {
            const float before = kPos - std::roundf((len - 1) * origin);
            const bool between = std::fabs((len - 1) * origin - std::floor((len - 1) * origin) - 0.5f) < 1e-6f;
            for (bool flipped : {false, true})
            {
                EXPECT_EQ(GetSpriteQuadEdge(kPos, len, 1, 1, origin, flipped, kOriginRule_Classic), before)
                    << len << " " << origin << " " << flipped;
                EXPECT_EQ(GetSpriteQuadEdge(kPos, len, 100, 100, origin, flipped, kOriginRule_Classic), before)
                    << len << " " << origin << " " << flipped;
            }
            const float plain = between ? before + 1.f : before;
            EXPECT_EQ(GetSpriteQuadEdge(kPos, len, 1, 1, origin, false, kOriginRule_MirrorAround), plain)
                << len << " " << origin;
            EXPECT_EQ(GetSpriteQuadEdge(kPos, len, 100, 100, origin, false, kOriginRule_MirrorAround), plain)
                << len << " " << origin;
            EXPECT_EQ(GetSpriteQuadEdge(kPos, len, 1, 1, origin, true, kOriginRule_MirrorAround), before)
                << len << " " << origin;
        }
    }
}

// Frames of different sizes map the pixels around the position to the same texels, relative to the origin
// texel, at every zoom; this is what keeps scaled animations from jumping between frames
TEST(SpritePlacement, NoDriftBetweenSizes)
{
    for (float origin : kOrigins)
        for (int zoom : kZooms)
            for (bool flipped : {false, true})
            {
                std::map<int, int> first;
                for (int len = 20; len <= 51; ++len)
                {
                    int on_edges = 0;
                    std::map<int, int> rel;
                    const int origin_texel = OriginTexel(len, origin, flipped);
                    for (const auto &pt : SampleSprite(len, zoom, origin, flipped, on_edges))
                        if (std::abs(pt.second - origin_texel) <= 8)
                            rel[pt.first] = pt.second - origin_texel;
                    if (first.empty())
                    {
                        first = rel;
                        continue;
                    }
                    for (const auto &pt : rel)
                    {
                        const auto it = first.find(pt.first);
                        if (it != first.end())
                            EXPECT_EQ(pt.second, it->second) << "origin " << origin << " zoom " << zoom << " flip "
                                                             << flipped << " len " << len << " px " << pt.first;
                    }
                }
            }
}

// A flipped image is the exact mirror of the unflipped one around the origin texel (centred origin)
TEST(SpritePlacement, FlipMirrorsAroundOrigin)
{
    for (int zoom : kZooms)
        for (int len = 20; len <= 51; ++len)
        {
            int on_edges = 0;
            const auto plain = SampleSprite(len, zoom, 0.5f, false, on_edges);
            const auto flipped = SampleSprite(len, zoom, 0.5f, true, on_edges);
            bool mirrored = false;
            for (int axis2 = 2 * kPos - 1; axis2 <= 2 * kPos + 1 && !mirrored; ++axis2)
            {
                mirrored = true;
                for (const auto &pt : flipped)
                {
                    const auto it = plain.find(axis2 - pt.first);
                    if (it != plain.end() && it->second != pt.second)
                        mirrored = false;
                }
            }
            EXPECT_TRUE(mirrored) << "zoom " << zoom << " len " << len;
        }
}

// No pixel centre falls on a texel edge, where the GPU's rounding would pick the texel
TEST(SpritePlacement, NoPixelCentreOnTexelEdge)
{
    for (float origin : kOrigins)
        for (int zoom : kZooms)
            for (bool flipped : {false, true})
                for (int len = 20; len <= 51; ++len)
                {
                    int on_edges = 0;
                    SampleSprite(len, zoom, origin, flipped, on_edges);
                    EXPECT_EQ(on_edges, 0)
                        << "origin " << origin << " zoom " << zoom << " flip " << flipped << " len " << len;
                }
}

// The origin texel stays over the position whenever the zoom leaves it a pixel centre to cover:
// always for a centred origin, and at zooms of 50% and up for the edges
TEST(SpritePlacement, OriginTexelCoversPosition)
{
    for (float origin : kOrigins)
        for (int zoom : kZooms)
            for (bool flipped : {false, true})
                for (int len = 20; len <= 51; ++len)
                {
                    int on_edges = 0;
                    const auto texels = SampleSprite(len, zoom, origin, flipped, on_edges);
                    const auto it = texels.find(kPos);
                    ASSERT_TRUE(it != texels.end()) << origin << " " << zoom << " " << flipped << " " << len;
                    EXPECT_EQ(it->second, OriginTexel(len, origin, flipped))
                        << "origin " << origin << " zoom " << zoom << " flip " << flipped << " len " << len;
                }
}

TEST(GfxDef, LegacyTransparency)
{
    // Test that every transparency which is a multiple of 10 is converted
    // forth and back without loosing precision
    const size_t arr_sz = 11;
    const int trans100[arr_sz] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    int trans255[arr_sz] = {0};
    int trans100_back[arr_sz] = {0};

    for (int i = 0; i < arr_sz; ++i)
    {
        trans255[i] = GfxDef::Trans100ToLegacyTrans255(trans100[i]);
        trans100_back[i] = GfxDef::LegacyTrans255ToTrans100(trans255[i]);
        ASSERT_TRUE(trans100[i] == trans100_back[i]);
    }
}

// The 4.0 Transparency script property over opacity reads back what AGS 4.0 read back, which kept
// the legacy 255-ranged transparency
TEST(GfxDef, Trans100OverOpacity)
{
    EXPECT_EQ(GfxDef::Trans100ToOpacity(0), 255);
    EXPECT_EQ(GfxDef::Trans100ToOpacity(100), 0);
    EXPECT_EQ(GfxDef::OpacityToTrans100(255), 0);
    EXPECT_EQ(GfxDef::OpacityToTrans100(0), 100);
    for (int t = 0; t <= 100; ++t)
    {
        const int legacy = GfxDef::Trans100ToLegacyTrans255(t);
        EXPECT_EQ(GfxDef::Trans100ToOpacity(t), GfxDef::LegacyTrans255ToAlpha255(legacy)) << t;
        EXPECT_EQ(GfxDef::OpacityToTrans100(GfxDef::Trans100ToOpacity(t)), GfxDef::LegacyTrans255ToTrans100(legacy))
            << t;
    }
    EXPECT_EQ(GfxDef::OpacityToTrans100(GfxDef::Trans100ToOpacity(37)), 38); // as in 4.0
    EXPECT_EQ(GfxDef::OpacityToTrans100(GfxDef::Trans100ToOpacity(50)), 50);
    for (int a = 0; a <= 255; ++a)
    {
        const int t = GfxDef::OpacityToTrans100(a);
        EXPECT_TRUE(t >= 0 && t <= 100) << a;
    }
}

namespace
{

// A sprite whose every pixel has its own colour: its x in the low byte (+ 1), its y in the next
// (allegro's rotation writes its error number: the library is started, as a program does)
std::unique_ptr<Bitmap> NumberedSprite(int w, int h)
{
    static const bool started = BitmapHelper::StartBitmapLibrary();
    EXPECT_TRUE(started);
    std::unique_ptr<Bitmap> bmp(new Bitmap(w, h, 32));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            bmp->PutPixel(x, y, 0xFF000000 | (y << 8) | (x + 1));
    return bmp;
}

} // namespace

TEST(SpriteRotation, SizeKeepsTheParity)
{
    EXPECT_EQ(Size(50, 31), RotateSize(Size(31, 50), 90.f));
    EXPECT_EQ(Size(51, 32), RotateSizeKeepingParity(Size(31, 50), 90.f));
    EXPECT_EQ(Size(31, 50), RotateSizeKeepingParity(Size(31, 50), 180.f));
    EXPECT_EQ(Size(50, 50), RotateSizeKeepingParity(Size(50, 50), 270.f));
    // a fraction of a degree counts: 115.8 and 117.1
    EXPECT_EQ(115, RotateSize(Size(100, 100), 10.f).Width);
    EXPECT_EQ(117, RotateSize(Size(100, 100), 10.9f).Width);
}

// A quarter, half and three quarter turn into a bitmap of the turned size move every pixel to its place and
// leave none out (RotateBlt's pivots were whole pixels, half a pixel off for an odd size)
TEST(SpriteRotation, RightAnglesMoveEveryPixel)
{
    for (const Size sz : {Size(4, 3), Size(5, 3), Size(4, 4), Size(5, 5), Size(1, 7), Size(31, 50)})
    {
        const int w = sz.Width, h = sz.Height;
        const std::unique_ptr<Bitmap> src = NumberedSprite(w, h);
        for (const int angle : {90, 180, 270})
        {
            const Size rot_sz = RotateSize(sz, static_cast<float>(angle));
            ASSERT_EQ((angle == 180) ? sz : Size(h, w), rot_sz) << w << "x" << h << " " << angle;
            Bitmap rot(rot_sz.Width, rot_sz.Height, 32);
            rot.ClearTransparent();
            rot.RotateBlt(src.get(), static_cast<float>(angle));
            int wrong = 0;
            for (int y = 0; y < rot_sz.Height; ++y)
                for (int x = 0; x < rot_sz.Width; ++x)
                {
                    // clockwise, the Y axis down
                    const int sx = (angle == 90) ? y : (angle == 180) ? (w - 1 - x) : (w - 1 - y);
                    const int sy = (angle == 90) ? (h - 1 - x) : (angle == 180) ? (h - 1 - y) : x;
                    wrong += rot.GetPixel(x, y) != src->GetPixel(sx, sy);
                }
            EXPECT_EQ(0, wrong) << w << "x" << h << " turned by " << angle;
        }
    }
}

// Turned about another point (the software camera turns about its pivot): a quarter turn about the left-top,
// put on the right-top of the turned bitmap, is the turn about the centre
TEST(SpriteRotation, TurnAboutAPivot)
{
    for (const Size sz : {Size(4, 3), Size(5, 3), Size(31, 50)})
    {
        const std::unique_ptr<Bitmap> src = NumberedSprite(sz.Width, sz.Height);
        Bitmap about_centre(sz.Height, sz.Width, 32), about_corner(sz.Height, sz.Width, 32);
        about_centre.ClearTransparent();
        about_corner.ClearTransparent();
        about_centre.RotateBlt(src.get(), 90.f);
        about_corner.RotateBlt(src.get(), Pointf(0.f, 0.f), Pointf(static_cast<float>(sz.Height), 0.f), 90.f);
        int wrong = 0;
        for (int y = 0; y < sz.Width; ++y)
            for (int x = 0; x < sz.Height; ++x)
                wrong += about_centre.GetPixel(x, y) != about_corner.GetPixel(x, y);
        EXPECT_EQ(0, wrong) << sz.Width << "x" << sz.Height;
    }
}

namespace
{

// What a GPU draws of a sprite numbered as NumberedSprite, turned clockwise by angle about the centre cx,cy of
// its quad: a pixel whose centre is inside, an edge through the centre counting on the top and the left (the
// centre nudged right and down), takes the nearest texel. Says whether the software renderer's colour sw (0
// outside) is that: on a texel edge, where a GPU's precision decides, either texel is.
bool AsGpuDraws(color_t sw, int x, int y, const Size &sprite, double cx, double cy, double angle)
{
    const int w = sprite.Width, h = sprite.Height;
    const double rad = Math::DegreesToRadians(angle);
    const double c = std::cos(rad), s = std::sin(rad);
    // the inverse turn
    const auto to_sprite = [&](double px, double py, double &sx, double &sy)
    {
        sx = c * (px - cx) + s * (py - cy) + w / 2.0;
        sy = -s * (px - cx) + c * (py - cy) + h / 2.0;
    };
    double tx, ty, sx, sy;
    to_sprite(x + 0.5 + 1e-7, y + 0.5 + 1e-9, tx, ty);
    const bool inside = tx > 0.0 && tx < w && ty > 0.0 && ty < h;
    if (!inside || !sw)
        return inside == (sw != 0);
    to_sprite(x + 0.5, y + 0.5, sx, sy);
    const auto texel_matches = [](int got, double at, int len)
    {
        const auto clamp = [len](int t) { return std::min(len - 1, std::max(0, t)); };
        const int edge = static_cast<int>(std::round(at));
        if (std::fabs(at - edge) < 1e-6)
            return got == clamp(edge - 1) || got == clamp(edge); // either texel beside the edge
        return got == clamp(static_cast<int>(std::floor(at)));
    };
    return texel_matches(static_cast<int>(sw & 0xFF) - 1, sx, w) && texel_matches((sw >> 8) & 0xFF, sy, h);
}

} // namespace

// The software renderer turns a sprite about its centre into a bitmap of RotateSizeKeepingParity and draws it
// at TurnedImagePos: it must draw what the hardware renderers draw, which turn the quad about its centre. The
// corner of the AABB moved the image by up to two pixels as it turned, and allegro, where the edges fell on
// pixel centres (31x50 at a quarter turn), dropped both the first and the last row.
TEST(SpriteRotation, TurnedImageDrawsWhatTheGpuDraws)
{
    const int ox = 200, oy = 300;
    for (const Size sz : {Size(31, 50), Size(32, 50), Size(20, 21)})
    {
        const int w = sz.Width, h = sz.Height;
        const std::unique_ptr<Bitmap> src = NumberedSprite(w, h);
        for (const Pointf origin : {Pointf(.5f, 1.f), Pointf(0.f, 0.f)})
        {
            const int left = ox - GetSpriteOriginTexel(w, origin.X, false, kOriginRule_MirrorAround);
            const int top = oy - GetSpriteOriginTexel(h, origin.Y, false, kOriginRule_MirrorAround);
            const double cx = left + w / 2.0, cy = top + h / 2.0;
            float worst_angle = 0.f;
            int worst_pixels = 0, right_angle_pixels = 0;
            for (int half_degrees = 1; half_degrees < 720; ++half_degrees)
            {
                const float angle = half_degrees / 2.f;
                const GraphicSpace gs(ox, oy, origin, sz, sz, RectWH(sz), angle, Pointf(.5f, .5f), Point(),
                                      kOriginRule_MirrorAround, kFlip_None);
                const Size rot_sz = RotateSizeKeepingParity(sz, angle);
                Bitmap rot(rot_sz.Width, rot_sz.Height, 32);
                rot.ClearTransparent();
                rot.RotateBlt(src.get(), angle);
                const Point at = gs.TurnedImagePos(rot_sz);
                // the pixels, with a margin around the image
                int differ = 0;
                for (int y = at.Y - 2; y < at.Y + rot_sz.Height + 2; ++y)
                    for (int x = at.X - 2; x < at.X + rot_sz.Width + 2; ++x)
                    {
                        const bool in_bmp =
                            x >= at.X && y >= at.Y && x < at.X + rot_sz.Width && y < at.Y + rot_sz.Height;
                        const color_t px = in_bmp ? rot.GetPixel(x - at.X, y - at.Y) : rot.GetMaskColor();
                        differ += !AsGpuDraws((px == rot.GetMaskColor()) ? 0 : px, x, y, sz, cx, cy, angle);
                    }
                if (half_degrees % 180 == 0)
                    right_angle_pixels += differ;
                if (differ > worst_pixels)
                {
                    worst_pixels = differ;
                    worst_angle = angle;
                }
            }
            const std::string what = std::to_string(w) + "x" + std::to_string(h) + " origin " +
                                     std::to_string(origin.X) + "," + std::to_string(origin.Y);
            // at a right angle exactly; at the others, the few pixels whose centre is within allegro's 16.16
            // precision of an edge (8 of 1550 at most, 31x50 at 89.5 degrees)
            EXPECT_EQ(0, right_angle_pixels) << what;
            EXPECT_LE(worst_pixels, (w + h) / 8) << what << ", at " << worst_angle << " degrees";
        }
    }
}

// The transform turns the graphic as the hardware renderers draw it (IDriverDependantBitmap::SetPivot): about
// the pivot relative to the graphic, its offset in pixels of the scaled size, mirrored on a flipped axis.
// TurnedImagePos tells where its centre goes.
TEST(SpriteRotation, TransformTurnsAboutThePivotAsTheRenderersDo)
{
    const Size sz(20, 10);
    const Pointf left_top(0.f, 0.f);
    // a 20x10 sprite at 100,100 by its left-top, turned a quarter about its left-top: the centre, 10,5 from
    // the pivot, goes 5 to the left and 10 down, to 95,110; the 10x20 image around it starts at 90,100
    const GraphicSpace gs(100, 100, Pointf(), sz, sz, RectWH(sz), 90.f, left_top);
    EXPECT_EQ(Point(90, 100), gs.TurnedImagePos(Size(10, 20)));
    // the centre pivot keeps the centre at 110,105
    const GraphicSpace centred(100, 100, Pointf(), sz, sz, RectWH(sz), 90.f);
    EXPECT_EQ(Point(105, 95), centred.TurnedImagePos(Size(10, 20)));
    // flipped horizontally, the pivot is the right-top: the centre, -10,5 from it, goes to 120-5,100-10
    const GraphicSpace flipped(100, 100, Pointf(), sz, sz, RectWH(sz), 90.f, left_top, Point(), kOriginRule_Classic,
                               kFlip_Horizontal);
    EXPECT_EQ(Point(110, 80), flipped.TurnedImagePos(Size(10, 20)));
    // the graphic's offset moves the pivot with the image
    const GraphicSpace offset(100, 100, Pointf(), sz, sz, RectWH(3, 4, 20, 10), 90.f, left_top);
    EXPECT_EQ(Point(93, 104), offset.TurnedImagePos(Size(10, 20)));
    // scaled to 40x20, the pivot offset 4,0 stays 4 pixels: the pivot at 104,100, the centre 16,10 from it
    // goes to 94,116, the 20x40 image starts at 84,96 (with the offset scaled, 8: 88,92)
    const GraphicSpace scaled(100, 100, Pointf(), sz, Size(40, 20), RectWH(sz), 90.f, left_top, Point(4, 0));
    EXPECT_EQ(Point(84, 96), scaled.TurnedImagePos(Size(20, 40)));
}

// A hit test reads the texel drawn on the pixel: a 32x10 sprite with its bottom centre at 100,100 is drawn from
// 85,91 (the origin texel 15 on the position), its last column at 116. The transform began half a pixel right
// of it and took the last column for the one before.
TEST(SpriteRotation, HitTestReadsTheDrawnTexel)
{
    const Size sz(32, 10);
    const GraphicSpace gs(100, 100, Pointf(.5f, 1.f), sz, sz, RectWH(sz), 0.f, Pointf(.5f, .5f), Point(),
                          kOriginRule_MirrorAround, kFlip_None);
    EXPECT_EQ(Point(0, 0), gs.WorldToLocal(85, 91));
    EXPECT_EQ(Point(31, 9), gs.WorldToLocal(116, 100));
    EXPECT_EQ(Rect(85, 91, 116, 100), gs.AABB());
}
