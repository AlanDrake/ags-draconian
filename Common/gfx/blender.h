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
// AGS specific color blending routines for transparency and tinting effects
//
//=============================================================================
#pragma once

#include "gfx/gfx_def.h"
#include "platform/types.h"

//
// Allegro's standard alpha blenders result in:
// - src and dst RGB are combined proportionally to src alpha
//   (src.rgb * src.alpha + dst.rgb * (1 - dst.alpha));
// - final alpha is zero.
// This blender is suggested for use with opaque destinations
// (ones without alpha channel).
//
/* Declared in Allegro's color.h:
void set_alpha_blender();
*/

// Customizable alpha blender that uses the supplied alpha value as src alpha,
// and preserves destination's alpha channel (if there was one);
void set_my_trans_blender(int r, int g, int b, int a);
// Argb2argb alpha blender combines RGBs proportionally to src alpha, but also
// applies dst alpha factor to the dst RGB used in the merge;
// The final alpha is calculated by multiplying two translucences (1 - .alpha).
// Custom alpha parameter, when not zero, is treated as fraction of source
// alpha that has to be used in color blending.
uint32_t _argb2argb_blender(uint32_t src_col, uint32_t dst_col, uint32_t src_alpha);

// Sets argb2argb for 32-bit mode, and provides appropriate funcs for blending 32-bit onto 15/16/24-bit destination
void set_argb2any_blender();

namespace AGS
{
namespace Common
{
typedef uint32_t (*PfnBlenderCb)(uint32_t x, uint32_t y, uint32_t n);

// For TransBlendBlt: draws the source over the destination at the given opacity (0-255);
// the result has no alpha.
void SetOpacityBlender(int opacity);
// For LitBlendBlt: mixes the source with the given color, by the amount the blit is given.
void SetTintBlender(int r, int g, int b);
// For LitBlendBlt: gives the source the hue and saturation of the given color, keeps its
// luminance and its alpha (32-bit only).
void SetColorizeBlender(int r, int g, int b);
// For LitBlendBlt: as SetColorizeBlender, and lowers the luminance by 255 minus the amount
// the blit is given.
void SetColorizeDimBlender(int r, int g, int b);
// For TransBlendBlt of a 24- or 32-bit image over itself: the fake gamma above 100,
// adds the image to itself by the given amount (0-255).
void SetGammaBrightenBlender(int amount);
// For TransBlendBlt of a 24- or 32-bit image over itself: the fake gamma below 100,
// mixes the image with its own burn by the given amount (0-255).
void SetGammaDarkenBlender(int amount);
} // namespace Common
} // namespace AGS
