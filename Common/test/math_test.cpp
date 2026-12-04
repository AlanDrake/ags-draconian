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
#include "gtest/gtest.h"
#include "util/math.h"
#include "util/scaling.h"

using namespace AGS::Common;

static void AxScale(int src, int dst)
{
    int x;
    AxisScaling sc;
    sc.Init(src, dst);
    x = sc.ScalePt(0);
    ASSERT_TRUE(x == 0);
    x = sc.ScalePt(src);
    ASSERT_TRUE(x == dst);
    x = sc.UnScalePt(dst);
    ASSERT_TRUE(x == src);
}

TEST(Math, AxisScaling)
{
    AxScale(100, 100);

    AxScale(100, 1000);
    AxScale(320, 1280);
    AxScale(200, 400);

    AxScale(1000, 100);
    AxScale(1280, 320);
    AxScale(400, 200);

    AxScale(300, 900);
    AxScale(100, 700);
    AxScale(200, 2200);

    AxScale(900, 300);
    AxScale(700, 100);
    AxScale(2200, 200);

    for (int i = 250; i < 2000; i += 25)
    {
        AxScale(200, i);
        AxScale(i, 200);
    }
}

// A point put at FirstPtUnScalingTo(x) is read back as x, and the point before it is not (the mouse cursor's
// position set by a script and read back: Mouse::SetPosition and Mouse::Poll).
TEST(Math, AxisScalingFirstPtUnScalingToIsReadBack)
{
    const int dst_offset = 80; // a letterboxed window
    for (int src : {180, 200, 320, 640, 1280})
    {
        for (int dst = src; dst <= src * 6; dst += 13)
        {
            AxisScaling sc;
            sc.Init(src, dst, 0, dst_offset);
            for (int x = 0; x < src; ++x)
            {
                const int pt = sc.FirstPtUnScalingTo(x);
                ASSERT_EQ(x, sc.UnScalePt(pt)) << src << " -> " << dst;
                if (x > 0) // UnScalePt is defined from the offset on
                    ASSERT_EQ(x - 1, sc.UnScalePt(pt - 1)) << src << " -> " << dst;
            }
        }
    }
    // ScalePt alone is read back one less: 320 game pixels in a 1000 pixel window
    AxisScaling sc;
    sc.Init(320, 1000);
    EXPECT_EQ(0, sc.UnScalePt(sc.ScalePt(1)));
    EXPECT_EQ(1, sc.UnScalePt(sc.FirstPtUnScalingTo(1)));
}

// Every point of RangeUnScalingTo(r) is read back inside r, and the points around it outside (Mouse::SetMoveLimit).
TEST(Math, PlaneScalingRangeUnScalingTo)
{
    PlaneScaling sc;
    sc.Init(Size(320, 200), RectWH(80, 0, 1000, 625));
    for (const Rect &r : {Rect(1, 1, 1, 1), Rect(10, 7, 99, 50), Rect(0, 0, 319, 199)})
    {
        const Rect dst = sc.RangeUnScalingTo(r);
        EXPECT_EQ(r.Left, sc.X.UnScalePt(dst.Left));
        EXPECT_EQ(r.Right, sc.X.UnScalePt(dst.Right));
        EXPECT_EQ(r.Top, sc.Y.UnScalePt(dst.Top));
        EXPECT_EQ(r.Bottom, sc.Y.UnScalePt(dst.Bottom));
        EXPECT_EQ(r.Right + 1, sc.X.UnScalePt(dst.Right + 1));
        EXPECT_EQ(r.Bottom + 1, sc.Y.UnScalePt(dst.Bottom + 1));
        if (r.Left > 0) // UnScalePt is defined from the offset on
        {
            EXPECT_EQ(r.Left - 1, sc.X.UnScalePt(dst.Left - 1));
            EXPECT_EQ(r.Top - 1, sc.Y.UnScalePt(dst.Top - 1));
        }
    }
}
