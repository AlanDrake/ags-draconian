/***********************************************************
 * AGSBlend                                                *
 *                                                         *
 * Author: Steven Poulton                                  *
 *                                                         *
 * Date: 09/01/2011                                        *
 *                                                         *
 * Description: An AGS Plugin to allow true Alpha Blending *
 *                                                         *
 ***********************************************************/

#pragma region Defines_and_Includes

#include "platform/platform.h"

#define MIN_EDITOR_VERSION 1
#define MIN_ENGINE_VERSION 3

#if (AGS_PLATFORM_OS_WINDOWS)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#if !defined(BUILTIN_PLUGINS)
#define THIS_IS_THE_PLUGIN
#endif

#include "plugin/agsplugin.h"

#if defined(BUILTIN_PLUGINS)
namespace agsblend
{
#endif

typedef unsigned char uint8;

#define DEFAULT_RGB_R_SHIFT_32 16
#define DEFAULT_RGB_G_SHIFT_32 8
#define DEFAULT_RGB_B_SHIFT_32 0
#define DEFAULT_RGB_A_SHIFT_32 24

#define abs(a)                        ((a) < 0 ? -(a) : (a))
#define ChannelBlend_Normal(B, L)     ((uint8)(B))
#define ChannelBlend_Lighten(B, L)    ((uint8)((L > B) ? L : B))
#define ChannelBlend_Darken(B, L)     ((uint8)((L > B) ? B : L))
#define ChannelBlend_Multiply(B, L)   ((uint8)((B * L) / 255))
#define ChannelBlend_Average(B, L)    ((uint8)((B + L) / 2))
#define ChannelBlend_Add(B, L)        ((uint8)(std::min(255, (B + L))))
#define ChannelBlend_Subtract(B, L)   ((uint8)((B + L < 255) ? 0 : (B + L - 255)))
#define ChannelBlend_Difference(B, L) ((uint8)(abs(B - L)))
#define ChannelBlend_Negation(B, L)   ((uint8)(255 - abs(255 - B - L)))
#define ChannelBlend_Screen(B, L)     ((uint8)(255 - (((255 - B) * (255 - L)) >> 8)))
#define ChannelBlend_Exclusion(B, L)  ((uint8)(B + L - 2 * B * L / 255))
#define ChannelBlend_Overlay(B, L)    ((uint8)((L < 128) ? (2 * B * L / 255) : (255 - 2 * (255 - B) * (255 - L) / 255)))
#define ChannelBlend_SoftLight(B, L)                              \
    ((uint8)((L < 128) ? (2 * ((B >> 1) + 64)) * ((float)L / 255) \
                       : (255 - (2 * (255 - ((B >> 1) + 64)) * (float)(255 - L) / 255))))
#define ChannelBlend_HardLight(B, L)   (ChannelBlend_Overlay(L, B))
#define ChannelBlend_ColorDodge(B, L)  ((uint8)((L == 255) ? L : std::min(255, ((B << 8) / (255 - L)))))
#define ChannelBlend_ColorBurn(B, L)   ((uint8)((L == 0) ? L : std::max(0, (255 - ((255 - B) << 8) / L))))
#define ChannelBlend_LinearDodge(B, L) (ChannelBlend_Add(B, L))
#define ChannelBlend_LinearBurn(B, L)  (ChannelBlend_Subtract(B, L))
#define ChannelBlend_LinearLight(B, L) \
    ((uint8)(L < 128) ? ChannelBlend_LinearBurn(B, (2 * L)) : ChannelBlend_LinearDodge(B, (2 * (L - 128))))
#define ChannelBlend_VividLight(B, L) \
    ((uint8)(L < 128) ? ChannelBlend_ColorBurn(B, (2 * L)) : ChannelBlend_ColorDodge(B, (2 * (L - 128))))
#define ChannelBlend_PinLight(B, L) \
    ((uint8)(L < 128) ? ChannelBlend_Darken(B, (2 * L)) : ChannelBlend_Lighten(B, (2 * (L - 128))))
#define ChannelBlend_HardMix(B, L)      ((uint8)((ChannelBlend_VividLight(B, L) < 128) ? 0 : 255))
#define ChannelBlend_Reflect(B, L)      ((uint8)((L == 255) ? L : std::min(255, (B * B / (255 - L)))))
#define ChannelBlend_Glow(B, L)         (ChannelBlend_Reflect(L, B))
#define ChannelBlend_Phoenix(B, L)      ((uint8)(std::min(B, L) - std::max(B, L) + 255))
#define ChannelBlend_Alpha(B, L, O)     ((uint8)(O * B + (1 - O) * L))
#define ChannelBlend_AlphaF(B, L, F, O) (ChannelBlend_Alpha(F(B, L), B, O))


#pragma endregion

#if (AGS_PLATFORM_OS_WINDOWS) && !defined(BUILTIN_PLUGINS)

// The standard Windows DLL entry point

BOOL APIENTRY DllMain(HANDLE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH: break;
    }
    return TRUE;
}
#endif

//define engine

IAGSEngine *engine;


#pragma region Color_Functions


int getr32(int c)
{
    return ((c >> DEFAULT_RGB_R_SHIFT_32) & 0xFF);
}


int getg32(int c)
{
    return ((c >> DEFAULT_RGB_G_SHIFT_32) & 0xFF);
}


int getb32(int c)
{
    return ((c >> DEFAULT_RGB_B_SHIFT_32) & 0xFF);
}


int geta32(int c)
{
    return ((c >> DEFAULT_RGB_A_SHIFT_32) & 0xFF);
}


int makeacol32(int r, int g, int b, int a)
{
    return ((r << DEFAULT_RGB_R_SHIFT_32) | (g << DEFAULT_RGB_G_SHIFT_32) | (b << DEFAULT_RGB_B_SHIFT_32) |
            (a << DEFAULT_RGB_A_SHIFT_32));
}

#pragma endregion

#pragma region Pixel32_Definition

struct Pixel32
{
public:
    Pixel32();
    ~Pixel32() = default;
    int GetColorAsInt();
    int Red;
    int Green;
    int Blue;
    int Alpha;
};

Pixel32::Pixel32()
{
    Red = 0;
    Blue = 0;
    Green = 0;
    Alpha = 0;
}

int Pixel32::GetColorAsInt()
{
    return makeacol32(Red, Green, Blue, Alpha);
}

#pragma endregion

/// <summary>
/// Gets the alpha value at coords x,y
/// </summary>
int GetAlpha(int sprite, int x, int y)
{
    BITMAP *engine_sprite = engine->GetSpriteGraphic(sprite);

    unsigned char **char_buffer = engine->GetRawBitmapSurface(engine_sprite);
    unsigned int **long_buffer = (unsigned int **)char_buffer;

    int alpha = geta32(long_buffer[y][x]);

    engine->ReleaseBitmapSurface(engine_sprite);

    return alpha;
}

/// <summary>
/// Sets the alpha value at coords x,y
/// </summary>
int PutAlpha(int sprite, int x, int y, int alpha)
{
    BITMAP *engine_sprite = engine->GetSpriteGraphic(sprite);

    unsigned char **char_buffer = engine->GetRawBitmapSurface(engine_sprite);
    unsigned int **long_buffer = (unsigned int **)char_buffer;


    int r = getr32(long_buffer[y][x]);
    int g = getg32(long_buffer[y][x]);
    int b = getb32(long_buffer[y][x]);
    long_buffer[y][x] = makeacol32(r, g, b, alpha);

    engine->ReleaseBitmapSurface(engine_sprite);

    return alpha;
}


/// <summary>
///  Translates index from a 2D array to a 1D array
/// </summary>
int xytolocale(int x, int y, int width)
{
    return (y * width + x);
}

int HighPass(int sprite, int threshold)
{
    BITMAP *src = engine->GetSpriteGraphic(sprite);
    int src_width, src_height;

    engine->GetBitmapDimensions(src, &src_width, &src_height, nullptr);

    unsigned char **src_char_buffer = engine->GetRawBitmapSurface(src);
    unsigned int **src_long_buffer = (unsigned int **)src_char_buffer;

    for (int y = 0; y < src_height; y++)
    {
        for (int x = 0; x < src_width; x++)
        {
            int src_r = getb32(src_long_buffer[y][x]);
            int src_g = getg32(src_long_buffer[y][x]);
            int src_b = getr32(src_long_buffer[y][x]);
            int temp_max = std::max(src_r, src_g);
            int max_value = std::max(temp_max, src_b);
            int temp_min = std::min(src_r, src_g);
            int min_value = std::min(src_b, temp_min);
            int light = (max_value + min_value) / 2;
            if (light < threshold)
                src_long_buffer[y][x] = makeacol32(0, 0, 0, 0);
        }
    }

    return 0;
}


int Blur(int sprite, int radius)
{
    BITMAP *src = engine->GetSpriteGraphic(sprite);

    int src_width, src_height;
    engine->GetBitmapDimensions(src, &src_width, &src_height, nullptr);

    unsigned char **src_char_buffer = engine->GetRawBitmapSurface(src);
    unsigned int **src_long_buffer = (unsigned int **)src_char_buffer;
    int neg_radius = -1 * radius;

    //use a 1Dimensional array since the array is on the free store, not the stack
    Pixel32 *pixels =
        new Pixel32[(src_width + (radius * 2)) *
                    (src_height + (radius * 2))]; // this defines a copy of the individual channels in class form.
    Pixel32 *dest = new Pixel32
        [(src_width + (radius * 2)) *
         (src_height +
          (radius *
           2))]; // this is the destination sprite. both have a border all the way round equal to the radius for the blurring.
    Pixel32 *temp = new Pixel32[(src_width + (radius * 2)) * (src_height + (radius * 2))];


    int array_width = src_width + (radius * 2); //define the array width since its used many times in the algorithm


    for (int y = 0; y < src_height; y++)
    { //copy the sprite to the Pixels class array

        for (int x = 0; x < src_width; x++)
        {
            int locale = xytolocale(x + radius, y + radius, array_width);

            pixels[locale].Red = getr32(src_long_buffer[y][x]);
            pixels[locale].Green = getg32(src_long_buffer[y][x]);
            pixels[locale].Blue = getb32(src_long_buffer[y][x]);
            pixels[locale].Alpha = geta32(src_long_buffer[y][x]);
        }
    }


    int pixel_count = (radius * 2 + 1);
    for (int y = 0; y < src_height; y++)
    {
        int total_r = 0;
        int total_g = 0;
        int total_b = 0;
        int total_a = 0;

        // Process entire window for first pixel
        for (int kx = neg_radius; kx <= radius; kx++)
        {
            int locale = xytolocale(kx + radius, y + radius, array_width);
            total_a += pixels[locale].Alpha;
            total_r += (pixels[locale].Red * pixels[locale].Alpha) / 255;
            total_g += (pixels[locale].Green * pixels[locale].Alpha) / 255;
            total_b += (pixels[locale].Blue * pixels[locale].Alpha) / 255;
        }

        int locale = xytolocale(radius, y + radius, array_width);
        temp[locale].Red = total_r / pixel_count; // take an average and assign it to the destination array
        temp[locale].Green = total_g / pixel_count;
        temp[locale].Blue = total_b / pixel_count;
        temp[locale].Alpha = total_a / pixel_count;


        // Subsequent pixels just update window total
        for (int x = 1; x < src_width; x++)
        {
            // Subtract pixel leaving window
            int locale = xytolocale(x - 1, y + radius, array_width);
            total_a -= pixels[locale].Alpha;
            total_r -= (pixels[locale].Red * pixels[locale].Alpha) / 255;
            total_g -= (pixels[locale].Green * pixels[locale].Alpha) / 255;
            total_b -= (pixels[locale].Blue * pixels[locale].Alpha) / 255;


            // Add pixel entering window

            locale = xytolocale(x + radius + radius, y + radius, array_width);
            total_a += pixels[locale].Alpha;
            total_r += (pixels[locale].Red * pixels[locale].Alpha) / 255;
            total_g += (pixels[locale].Green * pixels[locale].Alpha) / 255;
            total_b += (pixels[locale].Blue * pixels[locale].Alpha) / 255;


            locale = xytolocale(x + radius, y + radius, array_width);
            temp[locale].Red = total_r / pixel_count; // take an average and assign it to the destination array
            temp[locale].Green = total_g / pixel_count;
            temp[locale].Blue = total_b / pixel_count;
            temp[locale].Alpha = total_a / pixel_count;
        }
    }


    for (int x = 0; x < src_width; x++)
    {
        int total_r = 0;
        int total_g = 0;
        int total_b = 0;
        int total_a = 0;

        // Process entire window for first pixel
        for (int ky = neg_radius; ky <= radius; ky++)
        {
            int locale = xytolocale(x + radius, ky + radius, array_width);
            total_a += temp[locale].Alpha;
            total_r += (temp[locale].Red * temp[locale].Alpha) / 255;
            total_g += (temp[locale].Green * temp[locale].Alpha) / 255;
            total_b += (temp[locale].Blue * temp[locale].Alpha) / 255;
        }

        int locale = xytolocale(x + radius, radius, array_width);
        dest[locale].Red = total_r / pixel_count; // take an average and assign it to the destination array
        dest[locale].Green = total_g / pixel_count;
        dest[locale].Blue = total_b / pixel_count;
        dest[locale].Alpha = total_a / pixel_count;


        // Subsequent pixels just update window total
        for (int y = 1; y < src_height; y++)
        {
            // Subtract pixel leaving window
            int locale = xytolocale(x + radius, y - 1, array_width);
            total_a -= temp[locale].Alpha;
            total_r -= (temp[locale].Red * temp[locale].Alpha) / 255;
            total_g -= (temp[locale].Green * temp[locale].Alpha) / 255;
            total_b -= (temp[locale].Blue * temp[locale].Alpha) / 255;


            // Add pixel entering window

            locale = xytolocale(x + radius, y + radius + radius, array_width);
            total_a += temp[locale].Alpha;
            total_r += (temp[locale].Red * temp[locale].Alpha) / 255;
            total_g += (temp[locale].Green * temp[locale].Alpha) / 255;
            total_b += (temp[locale].Blue * temp[locale].Alpha) / 255;


            locale = xytolocale(x + radius, y + radius, array_width);
            dest[locale].Red = total_r / pixel_count; // take an average and assign it to the destination array
            dest[locale].Green = total_g / pixel_count;
            dest[locale].Blue = total_b / pixel_count;
            dest[locale].Alpha = total_a / pixel_count;
        }
    }


    for (int y = 0; y < src_height; y++)
    {
        for (int x = 0; x < src_width; x++)
        {
            int locale = xytolocale(x + radius, y + radius, array_width);
            src_long_buffer[y][x] = dest[locale].GetColorAsInt(); //write the destination array to the main buffer
        }
    }
    delete[] pixels;
    delete[] dest;
    delete[] temp;
    engine->ReleaseBitmapSurface(src);
    delete src_long_buffer;
    delete src_char_buffer;
    return 0;
}

int Clamp(int val, int min, int max)
{
    if (val < min)
        return min;
    else if (val > max)
        return max;
    else
        return val;
}

int DrawSprite(int destination, int sprite, int x, int y, int draw_mode, int transparency)
{
    transparency = 100 - transparency;
    if (transparency == 0)
        return 0;

    int src_width, src_height, dest_width, dest_height;

    BITMAP *src = engine->GetSpriteGraphic(sprite);
    BITMAP *dest = engine->GetSpriteGraphic(destination);

    engine->GetBitmapDimensions(src, &src_width, &src_height, nullptr);
    engine->GetBitmapDimensions(dest, &dest_width, &dest_height, nullptr);

    if (x > dest_width || y > dest_height || x + src_width < 0 || y + src_height < 0)
        return 1; // offscreen

    unsigned char **src_char_buffer = engine->GetRawBitmapSurface(src);
    unsigned int **src_long_buffer = (unsigned int **)src_char_buffer;

    unsigned char **dest_char_buffer = engine->GetRawBitmapSurface(dest);
    unsigned int **dest_long_buffer = (unsigned int **)dest_char_buffer;


    if (src_width + x > dest_width)
        src_width = dest_width - x - 1;
    if (src_height + y > dest_height)
        src_height = dest_height - y - 1;

    int dest_x, dest_y;
    int src_r, src_g, src_b, src_a, dest_r, dest_g, dest_b, dest_a, final_r, final_g, final_b, final_a;
    unsigned int pixel_color;
    int start_y = 0;
    int start_x = 0;

    if (x < 0)
        start_x = -1 * x;
    if (y < 0)
        start_y = -1 * y;

    int y_count = 0;
    int x_count = 0;
    for (y_count = start_y; y_count < src_height; y_count++)
    {
        for (x_count = start_x; x_count < src_width; x_count++)
        {
            dest_x = x_count + x;
            dest_y = y_count + y;

            src_a = (geta32(src_long_buffer[y_count][x_count]));

            if (src_a != 0)
            {
                src_a = src_a * transparency / 100;
                src_r = getr32(src_long_buffer[y_count][x_count]);
                src_g = getg32(src_long_buffer[y_count][x_count]);
                src_b = getb32(src_long_buffer[y_count][x_count]);

                dest_r = getr32(dest_long_buffer[dest_y][dest_x]);
                dest_g = getg32(dest_long_buffer[dest_y][dest_x]);
                dest_b = getb32(dest_long_buffer[dest_y][dest_x]);
                dest_a = geta32(dest_long_buffer[dest_y][dest_x]);


                switch (draw_mode)
                {
                case 0:

                    final_r = src_r;
                    final_g = src_g;
                    final_b = src_b;
                    break;

                case 1:

                    final_r = ChannelBlend_Lighten(src_r, dest_r);
                    final_g = ChannelBlend_Lighten(src_g, dest_g);
                    final_b = ChannelBlend_Lighten(src_b, dest_b);
                    break;

                case 2:


                    final_r = ChannelBlend_Darken(src_r, dest_r);
                    final_g = ChannelBlend_Darken(src_g, dest_g);
                    final_b = ChannelBlend_Darken(src_b, dest_b);
                    break;

                case 3:


                    final_r = ChannelBlend_Multiply(src_r, dest_r);
                    final_g = ChannelBlend_Multiply(src_g, dest_g);
                    final_b = ChannelBlend_Multiply(src_b, dest_b);
                    break;

                case 4:


                    final_r = ChannelBlend_Add(src_r, dest_r);
                    final_g = ChannelBlend_Add(src_g, dest_g);
                    final_b = ChannelBlend_Add(src_b, dest_b);
                    break;

                case 5:


                    final_r = ChannelBlend_Subtract(src_r, dest_r);
                    final_g = ChannelBlend_Subtract(src_g, dest_g);
                    final_b = ChannelBlend_Subtract(src_b, dest_b);
                    break;

                case 6:


                    final_r = ChannelBlend_Difference(src_r, dest_r);
                    final_g = ChannelBlend_Difference(src_g, dest_g);
                    final_b = ChannelBlend_Difference(src_b, dest_b);
                    break;

                case 7:


                    final_r = ChannelBlend_Negation(src_r, dest_r);
                    final_g = ChannelBlend_Negation(src_g, dest_g);
                    final_b = ChannelBlend_Negation(src_b, dest_b);
                    break;

                case 8:


                    final_r = ChannelBlend_Screen(src_r, dest_r);
                    final_g = ChannelBlend_Screen(src_g, dest_g);
                    final_b = ChannelBlend_Screen(src_b, dest_b);
                    break;


                case 9:


                    final_r = ChannelBlend_Exclusion(src_r, dest_r);
                    final_g = ChannelBlend_Exclusion(src_g, dest_g);
                    final_b = ChannelBlend_Exclusion(src_b, dest_b);
                    break;


                case 10:


                    final_r = ChannelBlend_Overlay(src_r, dest_r);
                    final_g = ChannelBlend_Overlay(src_g, dest_g);
                    final_b = ChannelBlend_Overlay(src_b, dest_b);
                    break;


                case 11:


                    final_r = ChannelBlend_SoftLight(src_r, dest_r);
                    final_g = ChannelBlend_SoftLight(src_g, dest_g);
                    final_b = ChannelBlend_SoftLight(src_b, dest_b);
                    break;

                case 12:


                    final_r = ChannelBlend_HardLight(src_r, dest_r);
                    final_g = ChannelBlend_HardLight(src_g, dest_g);
                    final_b = ChannelBlend_HardLight(src_b, dest_b);
                    break;

                case 13:


                    final_r = ChannelBlend_ColorDodge(src_r, dest_r);
                    final_g = ChannelBlend_ColorDodge(src_g, dest_g);
                    final_b = ChannelBlend_ColorDodge(src_b, dest_b);
                    break;

                case 14:


                    final_r = ChannelBlend_ColorBurn(src_r, dest_r);
                    final_g = ChannelBlend_ColorBurn(src_g, dest_g);
                    final_b = ChannelBlend_ColorBurn(src_b, dest_b);
                    break;

                case 15:


                    final_r = ChannelBlend_LinearDodge(src_r, dest_r);
                    final_g = ChannelBlend_LinearDodge(src_g, dest_g);
                    final_b = ChannelBlend_LinearDodge(src_b, dest_b);
                    break;

                case 16:


                    final_r = ChannelBlend_LinearBurn(src_r, dest_r);
                    final_g = ChannelBlend_LinearBurn(src_g, dest_g);
                    final_b = ChannelBlend_LinearBurn(src_b, dest_b);
                    break;


                case 17:


                    final_r = ChannelBlend_LinearLight(src_r, dest_r);
                    final_g = ChannelBlend_LinearLight(src_g, dest_g);
                    final_b = ChannelBlend_LinearLight(src_b, dest_b);
                    break;


                case 18:


                    final_r = ChannelBlend_VividLight(src_r, dest_r);
                    final_g = ChannelBlend_VividLight(src_g, dest_g);
                    final_b = ChannelBlend_VividLight(src_b, dest_b);
                    break;

                case 19:


                    final_r = ChannelBlend_PinLight(src_r, dest_r);
                    final_g = ChannelBlend_PinLight(src_g, dest_g);
                    final_b = ChannelBlend_PinLight(src_b, dest_b);
                    break;

                case 20:


                    final_r = ChannelBlend_HardMix(src_r, dest_r);
                    final_g = ChannelBlend_HardMix(src_g, dest_g);
                    final_b = ChannelBlend_HardMix(src_b, dest_b);
                    break;

                case 21:


                    final_r = ChannelBlend_Reflect(src_r, dest_r);
                    final_g = ChannelBlend_Reflect(src_g, dest_g);
                    final_b = ChannelBlend_Reflect(src_b, dest_b);
                    break;

                case 22:


                    final_r = ChannelBlend_Glow(src_r, dest_r);
                    final_g = ChannelBlend_Glow(src_g, dest_g);
                    final_b = ChannelBlend_Glow(src_b, dest_b);
                    break;

                case 23:


                    final_r = ChannelBlend_Phoenix(src_r, dest_r);
                    final_g = ChannelBlend_Phoenix(src_g, dest_g);
                    final_b = ChannelBlend_Phoenix(src_b, dest_b);
                    break;
                }

                final_a = 255 - (255 - src_a) * (255 - dest_a) / 255;
                final_r = src_a * final_r / final_a + dest_a * dest_r * (255 - src_a) / final_a / 255;
                final_g = src_a * final_g / final_a + dest_a * dest_g * (255 - src_a) / final_a / 255;
                final_b = src_a * final_b / final_a + dest_a * dest_b * (255 - src_a) / final_a / 255;
                pixel_color = makeacol32(final_r, final_g, final_b, final_a);
                dest_long_buffer[dest_y][dest_x] = pixel_color;
            }
        }
    }

    engine->ReleaseBitmapSurface(src);
    engine->ReleaseBitmapSurface(dest);
    engine->NotifySpriteUpdated(destination);
    return 0;
}


int DrawAdd(int destination, int sprite, int x, int y, float scale)
{
    int src_width, src_height, dest_width, dest_height;

    BITMAP *src = engine->GetSpriteGraphic(sprite);
    BITMAP *dest = engine->GetSpriteGraphic(destination);

    engine->GetBitmapDimensions(src, &src_width, &src_height, nullptr);
    engine->GetBitmapDimensions(dest, &dest_width, &dest_height, nullptr);

    if (x > dest_width || y > dest_height)
        return 1; // offscreen

    unsigned char **src_char_buffer = engine->GetRawBitmapSurface(src);
    unsigned int **src_long_buffer = (unsigned int **)src_char_buffer;

    unsigned char **dest_char_buffer = engine->GetRawBitmapSurface(dest);
    unsigned int **dest_long_buffer = (unsigned int **)dest_char_buffer;

    if (src_width + x > dest_width)
        src_width = dest_width - x - 1;
    if (src_height + y > dest_height)
        src_height = dest_height - y - 1;

    int dest_x, dest_y;
    int src_r, src_g, src_b, src_a, dest_r, dest_g, dest_b, dest_a, final_r, final_g, final_b, final_a;
    unsigned int pixel_color;
    int y_count = 0;
    int x_count = 0;

    int start_y = 0;
    int start_x = 0;

    if (x < 0)
        start_x = -1 * x;
    if (y < 0)
        start_y = -1 * y;


    for (y_count = start_y; y_count < src_height; y_count++)
    {
        for (x_count = start_x; x_count < src_width; x_count++)
        {
            dest_x = x_count + x;
            dest_y = y_count + y;

            src_a = (geta32(src_long_buffer[y_count][x_count]));

            if (src_a != 0)
            {
                src_r = getr32(src_long_buffer[y_count][x_count]) * src_a / 255 * scale;
                src_g = getg32(src_long_buffer[y_count][x_count]) * src_a / 255 * scale;
                src_b = getb32(src_long_buffer[y_count][x_count]) * src_a / 255 * scale;
                dest_a = geta32(dest_long_buffer[dest_y][dest_x]);

                if (dest_a == 0)
                {
                    dest_r = 0;
                    dest_g = 0;
                    dest_b = 0;
                }
                else
                {
                    dest_r = getr32(dest_long_buffer[dest_y][dest_x]);
                    dest_g = getg32(dest_long_buffer[dest_y][dest_x]);
                    dest_b = getb32(dest_long_buffer[dest_y][dest_x]);
                }

                final_a = 255 - (255 - src_a) * (255 - dest_a) / 255;
                final_r = Clamp(src_r + dest_r, 0, 255);
                final_g = Clamp(src_g + dest_g, 0, 255);
                final_b = Clamp(src_b + dest_b, 0, 255);
                pixel_color = makeacol32(final_r, final_g, final_b, final_a);
                dest_long_buffer[dest_y][dest_x] = pixel_color;
            }
        }
    }

    engine->ReleaseBitmapSurface(src);
    engine->ReleaseBitmapSurface(dest);
    engine->NotifySpriteUpdated(destination);
    return 0;
}


int DrawAlpha(int destination, int sprite, int x, int y, int transparency)
{
    transparency = 100 - transparency;

    int src_width, src_height, dest_width, dest_height;

    BITMAP *src = engine->GetSpriteGraphic(sprite);
    BITMAP *dest = engine->GetSpriteGraphic(destination);

    engine->GetBitmapDimensions(src, &src_width, &src_height, nullptr);
    engine->GetBitmapDimensions(dest, &dest_width, &dest_height, nullptr);

    if (x > dest_width || y > dest_height)
        return 1; // offscreen

    unsigned char **src_char_buffer = engine->GetRawBitmapSurface(src);
    unsigned int **src_long_buffer = (unsigned int **)src_char_buffer;

    unsigned char **dest_char_buffer = engine->GetRawBitmapSurface(dest);
    unsigned int **dest_long_buffer = (unsigned int **)dest_char_buffer;

    if (src_width + x > dest_width)
        src_width = dest_width - x - 1;
    if (src_height + y > dest_height)
        src_height = dest_height - y - 1;

    int dest_x, dest_y;
    int src_r, src_g, src_b, src_a, dest_r, dest_g, dest_b, dest_a, final_r, final_g, final_b, final_a;

    int y_count = 0;
    int x_count = 0;

    int start_y = 0;
    int start_x = 0;

    if (x < 0)
        start_x = -1 * x;
    if (y < 0)
        start_y = -1 * y;


    for (y_count = start_y; y_count < src_height; y_count++)
    {
        for (x_count = start_x; x_count < src_width; x_count++)
        {
            dest_x = x_count + x;
            dest_y = y_count + y;

            src_a = (geta32(src_long_buffer[y_count][x_count]))*transparency / 100;

            if (src_a != 0)
            {
                src_r = getr32(src_long_buffer[y_count][x_count]);
                src_g = getg32(src_long_buffer[y_count][x_count]);
                src_b = getb32(src_long_buffer[y_count][x_count]);

                dest_r = getr32(dest_long_buffer[dest_y][dest_x]);
                dest_g = getg32(dest_long_buffer[dest_y][dest_x]);
                dest_b = getb32(dest_long_buffer[dest_y][dest_x]);
                dest_a = geta32(dest_long_buffer[dest_y][dest_x]);

                final_a = 255 - (255 - src_a) * (255 - dest_a) / 255;
                final_r = src_a * src_r / final_a + dest_a * dest_r * (255 - src_a) / final_a / 255;
                final_g = src_a * src_g / final_a + dest_a * dest_g * (255 - src_a) / final_a / 255;
                final_b = src_a * src_b / final_a + dest_a * dest_b * (255 - src_a) / final_a / 255;

                dest_long_buffer[dest_y][dest_x] = makeacol32(final_r, final_g, final_b, final_a);
            }
        }
    }

    engine->ReleaseBitmapSurface(src);
    engine->ReleaseBitmapSurface(dest);
    engine->NotifySpriteUpdated(destination);

    return 0;
}


#if (AGS_PLATFORM_OS_WINDOWS) && !defined(BUILTIN_PLUGINS)

//==============================================================================

// ***** Design time *****

IAGSEditor *editor; // Editor interface

const char *ourScriptHeader =
    "import int DrawAlpha(int destination, int sprite, int x, int y, int transparency);\r\n"
    "import int GetAlpha(int sprite, int x, int y);\r\n"
    "import int PutAlpha(int sprite, int x, int y, int alpha);\r\n"
    "import int Blur(int sprite, int radius);\r\n"
    "import int HighPass(int sprite, int threshold);\r\n"
    "import int DrawAdd(int destination, int sprite, int x, int y, float scale);\r\n"
    "import int DrawSprite(int destination, int sprite, int x, int y, int DrawMode, int trans);";


//------------------------------------------------------------------------------

LPCSTR AGS_GetPluginName()
{
    return ("AGSBlend");
}

//------------------------------------------------------------------------------

int AGS_EditorStartup(IAGSEditor *lpEditor)
{
    // User has checked the plugin to use it in their game

    // If it's an earlier version than what we need, abort.
    if (lpEditor->version < MIN_EDITOR_VERSION)
        return (-1);

    editor = lpEditor;
    editor->RegisterScriptHeader(ourScriptHeader);

    // Return 0 to indicate success
    return (0);
}

//------------------------------------------------------------------------------

void AGS_EditorShutdown()
{
    // User has un-checked the plugin from their game
    editor->UnregisterScriptHeader(ourScriptHeader);
}

//------------------------------------------------------------------------------

void AGS_EditorProperties(HWND parent) //*** optional ***
{
    // User has chosen to view the Properties of the plugin
    // We could load up an options dialog or something here instead
    /*	MessageBox(parent,
	           L"AGSBlend v1.0 By Calin Leafshade",
	           L"About",
			   MB_OK | MB_ICONINFORMATION);
         */
}

//------------------------------------------------------------------------------

int AGS_EditorSaveGame(char *buffer, int bufsize) //*** optional ***
{
    // Called by the editor when the current game is saved to disk.
    // Plugin configuration can be stored in [buffer] (max [bufsize] bytes)
    // Return the amount of bytes written in the buffer
    return (0);
}

//------------------------------------------------------------------------------

void AGS_EditorLoadGame(char *buffer, int bufsize) //*** optional ***
{
    // Called by the editor when a game is loaded from disk
    // Previous written data can be read from [buffer] (size [bufsize]).
    // Make a copy of the data, the buffer is freed after this function call.
}

//==============================================================================

#endif

// ***** Run time *****

// Engine interface

//------------------------------------------------------------------------------

#define REGISTER(x)    engine->RegisterScriptFunction(#x, (void *)(x));
#define STRINGIFY(s)   STRINGIFY_X(s)
#define STRINGIFY_X(s) #s

void AGS_EngineStartup(IAGSEngine *engine_api)
{
    engine = engine_api;

    // Make sure it's got the version with the features we need
    if (engine->version < MIN_ENGINE_VERSION)
        engine->AbortGame("Plugin needs engine version " STRINGIFY(MIN_ENGINE_VERSION) " or newer.");

    //register functions

    REGISTER(GetAlpha)
    REGISTER(PutAlpha)
    REGISTER(DrawAlpha)
    REGISTER(Blur)
    REGISTER(HighPass)
    REGISTER(DrawAdd)
    REGISTER(DrawSprite)
}

//------------------------------------------------------------------------------

void AGS_EngineShutdown()
{
    // Called by the game engine just before it exits.
    // This gives you a chance to free any memory and do any cleanup
    // that you need to do before the engine shuts down.
}

//------------------------------------------------------------------------------

intptr_t AGS_EngineOnEvent(int event, intptr_t data) //*** optional ***
{
    switch (event)
    {
        /*
		case AGSE_KEYPRESS:
		case AGSE_MOUSECLICK:
		case AGSE_POSTSCREENDRAW:
		case AGSE_PRESCREENDRAW:
		case AGSE_SAVEGAME:
		case AGSE_RESTOREGAME:
		case AGSE_PREGUIDRAW:
		case AGSE_LEAVEROOM:
		case AGSE_ENTERROOM:
		case AGSE_TRANSITIONIN:
		case AGSE_TRANSITIONOUT:
		case AGSE_FINALSCREENDRAW:
		case AGSE_TRANSLATETEXT:
		case AGSE_SCRIPTDEBUG:
		case AGSE_SPRITELOAD:
		case AGSE_PRERENDER:
		case AGSE_PRESAVEGAME:
		case AGSE_POSTRESTOREGAME:
*/
    default: break;
    }

    // Return 1 to stop event from processing further (when needed)
    return (0);
}

//------------------------------------------------------------------------------

int AGS_EngineDebugHook(const char *script_name, int line_num, int reserved) //*** optional ***
{
    // Can be used to debug scripts, see documentation
    return 0;
}

//------------------------------------------------------------------------------

void AGS_EngineInitGfx(const char *driver_id, void *data) //*** optional ***
{
    // This allows you to make changes to how the graphics driver starts up.
    // See documentation
}

//------------------------------------------------------------------------------

int AGS_PluginV2()
{
    return 1;
}

//..............................................................................


#if defined(BUILTIN_PLUGINS)
}
#endif
