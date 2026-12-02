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
// DrawingSurface.SetPixels32: the part of a script array that lands on a surface is what fits right of x and below
// y. The surface is a full-width sub-bitmap over the top rows of a taller bitmap, so rows written past the surface
// land in the parent's lower rows, where the test sees them instead of corrupting the heap.
//
//=============================================================================
#include <cstdint>
#include <memory>

#include "game/dynobj/script_drawing_surface.h"
#include "game/render/drawing_surface.h"
#include "gfx/bitmap.h"
#include "gtest/gtest.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/dynobj/dynobj_manager.h"

using namespace AGS::Common;

namespace
{

constexpr int kWidth = 4;
constexpr int kSurfaceHeight = 4;
constexpr int kParentHeight = 8;
constexpr int kUntouched = 0x00111111;

class SetPixelsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _parent.reset(BitmapHelper::CreateBitmap(kWidth, kParentHeight, 32));
        _parent->Clear(kUntouched);
        _view.reset(BitmapHelper::CreateSubBitmap(_parent.get(), RectWH(0, 0, kWidth, kSurfaceHeight)));
        _surface.linkedBitmapOnly = _view.get();
        _surface.isLinkedBitmapOnly = true;
    }

    // A script array of `count` 32-bit pixels, numbered from 1
    static DynObjectRef MakePixels(int count)
    {
        DynObjectRef arr = CCDynamicArray::CreateOld(count, sizeof(uint32_t), false);
        auto *pixels = static_cast<uint32_t *>(arr.Obj());
        for (int i = 0; i < count; ++i)
            pixels[i] = static_cast<uint32_t>(i + 1);
        return arr;
    }

    int Pixel(int x, int y) const { return _parent->GetPixel(x, y); }

    std::unique_ptr<Bitmap> _parent;
    std::unique_ptr<Bitmap> _view;
    ScriptDrawingSurface _surface;
};

TEST_F(SetPixelsTest, RowsBelowTheSurfaceAreNotWritten)
{
    // 4 rows from y 2: rows 2 and 3 fit, rows 4 and 5 would be past the surface
    const DynObjectRef arr = MakePixels(kWidth * 4);
    DrawingSurface_SetPixels32(&_surface, arr.Obj(), 0, 2, kWidth, 4);
    for (int x = 0; x < kWidth; ++x)
    {
        EXPECT_EQ(kUntouched, Pixel(x, 1));
        EXPECT_EQ(x + 1, Pixel(x, 2));
        EXPECT_EQ(kWidth + x + 1, Pixel(x, 3));
        for (int y = kSurfaceHeight; y < kParentHeight; ++y)
            EXPECT_EQ(kUntouched, Pixel(x, y)) << "row " << y << " is past the surface";
    }
}

TEST_F(SetPixelsTest, ColumnsRightOfTheSurfaceAreNotWritten)
{
    // Rows of 4 pixels from x 2: the first two of each row fit
    const DynObjectRef arr = MakePixels(kWidth * 2);
    DrawingSurface_SetPixels32(&_surface, arr.Obj(), 2, 0, kWidth, 2);
    EXPECT_EQ(kUntouched, Pixel(1, 0));
    EXPECT_EQ(1, Pixel(2, 0));
    EXPECT_EQ(2, Pixel(3, 0));
    EXPECT_EQ(kUntouched, Pixel(0, 1));
    EXPECT_EQ(kWidth + 1, Pixel(2, 1));
    EXPECT_EQ(kWidth + 2, Pixel(3, 1));
    EXPECT_EQ(kUntouched, Pixel(2, 2));
}

TEST_F(SetPixelsTest, ShortArrayWritesOnlyItsFullRows)
{
    // 6 pixels make one full row of 4
    const DynObjectRef arr = MakePixels(6);
    DrawingSurface_SetPixels32(&_surface, arr.Obj(), 0, 0, kWidth, kSurfaceHeight);
    EXPECT_EQ(kWidth, Pixel(kWidth - 1, 0));
    EXPECT_EQ(kUntouched, Pixel(0, 1));
}

TEST_F(SetPixelsTest, ZeroWidthOrHeightWritesNothing)
{
    const DynObjectRef arr = MakePixels(kWidth * kSurfaceHeight);
    DrawingSurface_SetPixels32(&_surface, arr.Obj(), 0, 0, 0, kSurfaceHeight);
    DrawingSurface_SetPixels32(&_surface, arr.Obj(), 0, 0, kWidth, 0);
    for (int y = 0; y < kParentHeight; ++y)
    {
        for (int x = 0; x < kWidth; ++x)
            EXPECT_EQ(kUntouched, Pixel(x, y));
    }
}

} // namespace
