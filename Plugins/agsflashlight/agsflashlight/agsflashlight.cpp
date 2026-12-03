/*

This is not the AGS Flashlight plugin,
but a workalike plugin created by JJS for the AGS engine PSP port.

*/

#include "platform/platform.h"

#if (AGS_PLATFORM_OS_WINDOWS)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#pragma warning(disable : 4244)
#endif

#if !defined(BUILTIN_PLUGINS)
#define THIS_IS_THE_PLUGIN
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plugin/agsplugin.h"

#if defined(BUILTIN_PLUGINS)
namespace agsflashlight
{
#endif

#if defined(__GNUC__)
inline unsigned long _blender_alpha16_bgr(unsigned long y) __attribute__((always_inline));
inline void calc_x_n(unsigned long bla) __attribute__((always_inline));
#endif

const unsigned int Magic = 0xBABE0000;
const unsigned int Version = 2;
const unsigned int SaveMagic = Magic + Version;
const float PI = 3.14159265f;

int screen_width = 320;
int screen_height = 200;
int screen_color_depth = 16;

IAGSEngine *engine;

bool g_BitmapMustBeUpdated = true;

int g_RedTint = 0;
int g_GreenTint = 0;
int g_BlueTint = 0;

int g_DarknessLightLevel = 100;
int g_BrightnessLightLevel = 100;
int g_DarknessSize = 0;
int g_DarknessDiameter = 0;
int g_BrightnessSize = 0;

int g_FlashlightX = 0;
int g_FlashlightY = 0;
int g_FlashlightDrawAtX = 0;
int g_FlashlightDrawAtY = 0;

bool g_FlashlightFollowMouse = false;

int g_FollowCharacterId = 0;
int g_FollowCharacterDx = 0;
int g_FollowCharacterDy = 0;
int g_FollowCharacterHorz = 0;
int g_FollowCharacterVert = 0;

AGSCharacter *g_FollowCharacter = nullptr;

BITMAP *g_LightBitmap = nullptr;

// Imported script functions
typedef int (*SCAPI_CHARACTER_GETX)(AGSCharacter *ch);
typedef int (*SCAPI_CHARACTER_GETY)(AGSCharacter *ch);
typedef int (*SCAPI_CHARACTER_GETLOOP)(AGSCharacter *ch);

SCAPI_CHARACTER_GETX Character_GetX = nullptr;
SCAPI_CHARACTER_GETY Character_GetY = nullptr;
SCAPI_CHARACTER_GETLOOP Character_GetLoop = nullptr;

// This function is from Allegro, split for more performance.

/* _blender_alpha16_bgr
 *  Combines a 32 bit RGBA sprite with a 16 bit RGB destination, optimised
 *  for when one pixel is in an RGB layout and the other is BGR.
 */

unsigned long x, n;

inline void calc_x_n(unsigned long _x)
{
    x = _x;

    n = x >> 24;

    if (n)
        n = (n + 1) / 8;

    x = ((x >> 19) & 0x001F) | ((x >> 5) & 0x07E0) | ((x << 8) & 0xF800);

    x = (x | (x << 16)) & 0x7E0F81F;
}


inline unsigned long _blender_alpha16_bgr(unsigned long y)
{
    unsigned long result;

    y = ((y & 0xFFFF) | (y << 16)) & 0x7E0F81F;

    result = ((x - y) * n / 32 + y) & 0x7E0F81F;

    return ((result & 0xFFFF) | (result >> 16));
}


inline void setPixel(int x, int y, int color, unsigned int *pixel)
{
    if ((x >= g_DarknessDiameter) || (y >= g_DarknessDiameter) || (x < 0) || (y < 0))
        return;

    *(pixel + (y * g_DarknessDiameter) + x) = color;
}


void plotCircle(int center_x, int center_y, int r, unsigned int color)
{
    unsigned int *pixel = *reinterpret_cast<unsigned int **>(engine->GetRawBitmapSurface(g_LightBitmap));

    int x = -r;
    int y = 0;
    int err = 2 - 2 * r;

    do
    {
        setPixel(center_x - x, center_y + y, color, pixel); //   I. Quadrant
        setPixel(center_x - x - 1, center_y + y, color, pixel);

        setPixel(center_x - y, center_y - x, color, pixel); // II. Quadrant
        setPixel(center_x - y, center_y - x - 1, color, pixel);

        setPixel(center_x + x, center_y - y, color, pixel); // III. Quadrant
        setPixel(center_x + x + 1, center_y - y, color, pixel);

        setPixel(center_x + y, center_y + x, color, pixel); //  IV. Quadrant
        setPixel(center_x + y, center_y + x + 1, color, pixel);

        r = err;
        if (r > x)
            err += ++x * 2 + 1;

        if (r <= y)
            err += ++y * 2 + 1;
    } while (x < 0);

    engine->ReleaseBitmapSurface(g_LightBitmap);
}


void ClipToRange(int &variable, int min, int max)
{
    if (variable < min)
        variable = min;

    if (variable > max)
        variable = max;
}


void AlphaBlendBitmap()
{
    unsigned short *dest_pixel =
        *reinterpret_cast<unsigned short **>(engine->GetRawBitmapSurface(engine->GetVirtualScreen()));
    unsigned int *source_pixel = *reinterpret_cast<unsigned int **>(engine->GetRawBitmapSurface(g_LightBitmap));

    unsigned short *current_dest_pixel = dest_pixel;
    unsigned int *current_source_pixel = source_pixel;

    int x, y;

    int target_x = (g_FlashlightDrawAtX > -1) ? g_FlashlightDrawAtX : 0;
    int target_y = (g_FlashlightDrawAtY > -1) ? g_FlashlightDrawAtY : 0;

    int start_x = (g_FlashlightDrawAtX < 0) ? -1 * g_FlashlightDrawAtX : 0;
    int end_x = (g_FlashlightDrawAtX + g_DarknessDiameter < screen_width)
                    ? g_DarknessDiameter
                    : g_DarknessDiameter - ((g_FlashlightDrawAtX + g_DarknessDiameter) - screen_width);

    int start_y = (g_FlashlightDrawAtY < 0) ? -1 * g_FlashlightDrawAtY : 0;
    int end_y = (g_FlashlightDrawAtY + g_DarknessDiameter < screen_height)
                    ? g_DarknessDiameter
                    : g_DarknessDiameter - ((g_FlashlightDrawAtY + g_DarknessDiameter) - screen_height);

    for (y = 0; y < end_y - start_y; y++)
    {
        current_dest_pixel = dest_pixel + (y + target_y) * screen_width + target_x;
        current_source_pixel = source_pixel + (y + start_y) * g_DarknessDiameter + start_x;

        for (x = 0; x < end_x - start_x; x++)
        {
            calc_x_n(*current_source_pixel);
            *current_dest_pixel = (unsigned short)_blender_alpha16_bgr(*current_dest_pixel);

            current_dest_pixel++;
            current_source_pixel++;
        }
    }

    engine->ReleaseBitmapSurface(engine->GetVirtualScreen());
    engine->ReleaseBitmapSurface(g_LightBitmap);
}


void DrawTint()
{
    int x, y;
    BITMAP *screen = engine->GetVirtualScreen();
    unsigned short *dest_pixel = *reinterpret_cast<unsigned short **>(engine->GetRawBitmapSurface(screen));

    int32 red, blue, green, alpha;

    for (y = 0; y < screen_height; y++)
    {
        for (x = 0; x < screen_width; x++)
        {
            engine->GetRawColorComponents(16, *dest_pixel, &red, &green, &blue, &alpha);

            if (g_RedTint != 0)
            {
                red += g_RedTint * 8;
                if (red > 255)
                    red = 255;
                else if (red < 0)
                    red = 0;
            }

            if (g_BlueTint != 0)
            {
                blue += g_BlueTint * 8;
                if (blue > 255)
                    blue = 255;
                else if (blue < 0)
                    blue = 0;
            }

            if (g_GreenTint != 0)
            {
                green += g_GreenTint * 8;
                if (green > 255)
                    green = 255;
                else if (green < 0)
                    green = 0;
            }

            *dest_pixel = engine->MakeRawColorPixel(16, red, green, blue, alpha);
            dest_pixel++;
        }
    }

    engine->ReleaseBitmapSurface(screen);
}


void DrawDarkness()
{
    int x, y;
    unsigned int color = (255 - (int)((float)g_DarknessLightLevel * 2.55f)) << 24;
    BITMAP *screen = engine->GetVirtualScreen();
    unsigned short *dest_pixel = *reinterpret_cast<unsigned short **>(engine->GetRawBitmapSurface(screen));
    unsigned short *current_pixel;

    calc_x_n(color);

    if (g_DarknessSize == 0)
    {
        // Whole screen.
        for (x = 0; x < screen_width * screen_height; x++)
        {
            *dest_pixel = (unsigned short)_blender_alpha16_bgr(*dest_pixel);
            dest_pixel++;
        }
    }
    else
    {
        // Top.
        if (g_FlashlightDrawAtY > -1)
        {
            current_pixel = dest_pixel;
            for (y = 0; y < g_FlashlightDrawAtY; y++)
            {
                for (x = 0; x < screen_width; x++)
                {
                    *current_pixel = (unsigned short)_blender_alpha16_bgr(*current_pixel);
                    current_pixel++;
                }
            }
        }

        // Bottom.
        if (g_FlashlightDrawAtY + g_DarknessDiameter < screen_height)
        {
            current_pixel = dest_pixel + (g_FlashlightDrawAtY + g_DarknessDiameter) * screen_width;
            for (y = g_FlashlightDrawAtY + g_DarknessDiameter; y < screen_height; y++)
            {
                for (x = 0; x < screen_width; x++)
                {
                    *current_pixel = (unsigned short)_blender_alpha16_bgr(*current_pixel);
                    current_pixel++;
                }
            }
        }

        // Left.
        if (g_FlashlightDrawAtX > 0)
        {
            current_pixel = dest_pixel;
            int start_point = (g_FlashlightDrawAtY > 0) ? g_FlashlightDrawAtY : 0;
            int end_point = (g_FlashlightDrawAtY + g_DarknessDiameter >= screen_height)
                                ? screen_height + 1
                                : g_FlashlightDrawAtY + g_DarknessDiameter + 1;
            for (y = start_point; y < end_point; y++)
            {
                for (x = 0; x < g_FlashlightDrawAtX; x++)
                {
                    *current_pixel = (unsigned short)_blender_alpha16_bgr(*current_pixel);
                    current_pixel++;
                }

                current_pixel = dest_pixel + screen_width * y;
            }
        }

        // Right.
        if (g_FlashlightDrawAtX + g_DarknessDiameter < screen_width)
        {
            current_pixel = dest_pixel + (g_FlashlightDrawAtX + g_DarknessDiameter);
            int start_point = (g_FlashlightDrawAtY > 0) ? g_FlashlightDrawAtY : 0;
            int end_point = (g_FlashlightDrawAtY + g_DarknessDiameter >= screen_height)
                                ? screen_height + 1
                                : g_FlashlightDrawAtY + g_DarknessDiameter + 1;
            for (y = start_point; y < end_point; y++)
            {
                for (x = g_FlashlightDrawAtX + g_DarknessDiameter; x < screen_width; x++)
                {
                    *current_pixel = (unsigned short)_blender_alpha16_bgr(*current_pixel);
                    current_pixel++;
                }

                current_pixel = dest_pixel + screen_width * y + (g_FlashlightDrawAtX + g_DarknessDiameter);
            }
        }
    }

    engine->ReleaseBitmapSurface(screen);
}


void CreateLightBitmap()
{
    if (g_DarknessSize == 0)
        return;

    if (g_LightBitmap)
        engine->FreeBitmap(g_LightBitmap);

    g_LightBitmap = engine->CreateBlankBitmap(g_DarknessDiameter, g_DarknessDiameter, 32);

    // Fill with darkness color.
    unsigned int color = (255 - (int)((float)g_DarknessLightLevel * 2.55f)) << 24;
    unsigned int *pixel = *reinterpret_cast<unsigned int **>(engine->GetRawBitmapSurface(g_LightBitmap));

    int i;
    for (i = 0; i < g_DarknessDiameter * g_DarknessDiameter; i++)
        *pixel++ = (unsigned int)color;

    // Draw light circle if wanted.
    if (g_DarknessSize > 0)
    {
        int current_value = 0;
        color = (255 - (int)((float)g_BrightnessLightLevel * 2.55f));
        unsigned int target_color = ((255 - (int)((float)g_DarknessLightLevel * 2.55f)));

        int increment = (target_color - color) / (g_DarknessSize - g_BrightnessSize);
        float perfect_increment = (float)(target_color - color) / (float)(g_DarknessSize - g_BrightnessSize);

        float error_term;

        for (i = g_BrightnessSize; i < g_DarknessSize; i++)
        {
            error_term = (perfect_increment * (i - g_BrightnessSize)) - current_value;

            if (error_term >= 1.0f)
                increment++;
            else if (error_term <= -1.0f)
                increment--;

            current_value += increment;

            if (current_value > target_color)
                current_value = target_color;

            plotCircle(g_DarknessSize, g_DarknessSize, i, (current_value << 24) + color);
        }
    }

    // Draw inner fully lit circle.
    if (g_BrightnessSize > 0)
    {
        color = (255 - (int)((float)g_BrightnessLightLevel * 2.55f)) << 24;

        for (i = 0; i < g_BrightnessSize; i++)
            plotCircle(g_DarknessSize, g_DarknessSize, i, color);
    }

    engine->ReleaseBitmapSurface(g_LightBitmap);
}


void Update()
{
    if (g_BitmapMustBeUpdated)
    {
        CreateLightBitmap();
        g_BitmapMustBeUpdated = false;
    }

    if (g_FlashlightFollowMouse)
    {
        engine->GetMousePosition(&g_FlashlightX, &g_FlashlightY);
    }
    else if (g_FollowCharacter != nullptr)
    {
        int char_x = Character_GetX(g_FollowCharacter);
        int char_y = Character_GetY(g_FollowCharacter);
        g_FlashlightX = char_x + g_FollowCharacterDx;
        g_FlashlightY = char_y + g_FollowCharacterDy;

        if ((g_FollowCharacterHorz != 0) || (g_FollowCharacterVert != 0))
        {
            switch (Character_GetLoop(g_FollowCharacter))
            {
            // Down
            case 0:
            case 4:
            case 6: g_FlashlightY += g_FollowCharacterVert; break;

            // Up
            case 3:
            case 5:
            case 7: g_FlashlightY -= g_FollowCharacterVert; break;

            // Left
            case 1: g_FlashlightX -= g_FollowCharacterHorz; break;

            // Right:
            case 2: g_FlashlightX += g_FollowCharacterHorz; break;
            }
        }
    }

    g_FlashlightDrawAtX = g_FlashlightX - g_DarknessSize;
    g_FlashlightDrawAtY = g_FlashlightY - g_DarknessSize;


    if ((g_GreenTint != 0) || (g_RedTint != 0) || (g_BlueTint != 0))
        DrawTint();

    if (g_DarknessSize > 0)
        AlphaBlendBitmap();

    if (g_DarknessLightLevel != 100)
        DrawDarkness();

    engine->MarkRegionDirty(0, 0, screen_width, screen_height);
}

static size_t engineFileRead(void *ptr, size_t size, size_t count, long file_handle)
{
    auto total_bytes = engine->FRead(ptr, size * count, file_handle);
    return total_bytes / size;
}

static size_t engineFileWrite(const void *ptr, size_t size, size_t count, long file_handle)
{
    auto total_bytes = engine->FWrite(const_cast<void *>(ptr), size * count, file_handle);
    return total_bytes / size;
}

void RestoreGame(long file)
{
    unsigned int save_version = 0;
    engineFileRead(&save_version, sizeof(save_version), 1, file);

    if (save_version != SaveMagic)
    {
        engine->AbortGame("agsflashlight: bad save.");
    }

    engineFileRead(&g_RedTint, 4, 1, file);
    engineFileRead(&g_GreenTint, 4, 1, file);
    engineFileRead(&g_BlueTint, 4, 1, file);

    engineFileRead(&g_DarknessLightLevel, 4, 1, file);
    engineFileRead(&g_BrightnessLightLevel, 4, 1, file);
    engineFileRead(&g_DarknessSize, 4, 1, file);
    engineFileRead(&g_DarknessDiameter, 4, 1, file);
    engineFileRead(&g_BrightnessSize, 4, 1, file);

    engineFileRead(&g_FlashlightX, 4, 1, file);
    engineFileRead(&g_FlashlightY, 4, 1, file);

    engineFileRead(&g_FlashlightFollowMouse, 4, 1, file);

    engineFileRead(&g_FollowCharacterId, 4, 1, file);
    engineFileRead(&g_FollowCharacterDx, 4, 1, file);
    engineFileRead(&g_FollowCharacterDy, 4, 1, file);
    engineFileRead(&g_FollowCharacterHorz, 4, 1, file);
    engineFileRead(&g_FollowCharacterVert, 4, 1, file);

    if (g_FollowCharacterId != 0)
        g_FollowCharacter = engine->GetCharacter(g_FollowCharacterId);

    g_BitmapMustBeUpdated = true;
}


void SaveGame(long file)
{
    engineFileWrite(&SaveMagic, sizeof(SaveMagic), 1, file);

    engineFileWrite(&g_RedTint, 4, 1, file);
    engineFileWrite(&g_GreenTint, 4, 1, file);
    engineFileWrite(&g_BlueTint, 4, 1, file);

    engineFileWrite(&g_DarknessLightLevel, 4, 1, file);
    engineFileWrite(&g_BrightnessLightLevel, 4, 1, file);
    engineFileWrite(&g_DarknessSize, 4, 1, file);
    engineFileWrite(&g_DarknessDiameter, 4, 1, file);
    engineFileWrite(&g_BrightnessSize, 4, 1, file);

    engineFileWrite(&g_FlashlightX, 4, 1, file);
    engineFileWrite(&g_FlashlightY, 4, 1, file);

    engineFileWrite(&g_FlashlightFollowMouse, 4, 1, file);

    engineFileWrite(&g_FollowCharacterId, 4, 1, file);
    engineFileWrite(&g_FollowCharacterDx, 4, 1, file);
    engineFileWrite(&g_FollowCharacterDy, 4, 1, file);
    engineFileWrite(&g_FollowCharacterHorz, 4, 1, file);
    engineFileWrite(&g_FollowCharacterVert, 4, 1, file);
}


// ********************************************
// ************  AGS Interface  ***************
// ********************************************


void SetFlashlightTint(int red_tint, int green_tint, int blue_tint)
{
    ClipToRange(red_tint, -31, 31);
    ClipToRange(green_tint, -31, 31);
    ClipToRange(blue_tint, -31, 31);

    if ((red_tint != g_RedTint) || (green_tint != g_GreenTint) || (blue_tint != g_BlueTint))
        g_BitmapMustBeUpdated = true;

    g_RedTint = red_tint;
    g_GreenTint = green_tint;
    g_BlueTint = blue_tint;
}

int GetFlashlightTintRed()
{
    return g_RedTint;
}

int GetFlashlightTintGreen()
{
    return g_GreenTint;
}

int GetFlashlightTintBlue()
{
    return g_BlueTint;
}

int GetFlashlightMinLightLevel()
{
    return 0;
}

int GetFlashlightMaxLightLevel()
{
    return 100;
}

void SetFlashlightDarkness(int light_level)
{
    ClipToRange(light_level, 0, 100);

    if (light_level != g_DarknessLightLevel)
    {
        g_BitmapMustBeUpdated = true;
        g_DarknessLightLevel = light_level;

        if (g_DarknessLightLevel > g_BrightnessLightLevel)
            g_BrightnessLightLevel = g_DarknessLightLevel;
    }
}

int GetFlashlightDarkness()
{
    return g_DarknessLightLevel;
}

void SetFlashlightDarknessSize(int size)
{
    if (size != g_DarknessSize)
    {
        g_BitmapMustBeUpdated = true;
        g_DarknessSize = size;
        g_DarknessDiameter = g_DarknessSize * 2;
    }
}

int GetFlashlightDarknessSize()
{
    return g_DarknessSize;
}


void SetFlashlightBrightness(int light_level)
{
    ClipToRange(light_level, 0, 100);

    if (light_level != g_BrightnessLightLevel)
    {
        g_BitmapMustBeUpdated = true;
        g_BrightnessLightLevel = light_level;

        if (g_BrightnessLightLevel < g_DarknessLightLevel)
            g_DarknessLightLevel = g_BrightnessLightLevel;
    }
}

int GetFlashlightBrightness()
{
    return g_BrightnessLightLevel;
}

void SetFlashlightBrightnessSize(int size)
{
    if (size != g_BrightnessSize)
    {
        g_BitmapMustBeUpdated = true;
        g_BrightnessSize = size;
    }
}

int GetFlashlightBrightnessSize()
{
    return g_BrightnessSize;
}

void SetFlashlightPosition(int x, int y)
{
    g_FlashlightX = x;
    g_FlashlightY = y;
}

int GetFlashlightPositionX()
{
    return g_FlashlightX;
}

int GetFlashlightPositionY()
{
    return g_FlashlightY;
}

void SetFlashlightFollowMouse(int is_on)
{
    g_FlashlightFollowMouse = (is_on != 0);
}

int GetFlashlightFollowMouse()
{
    return g_FlashlightFollowMouse ? 1 : 0;
}

void SetFlashlightFollowCharacter(int char_id, int dx, int dy, int horz, int vert)
{
    g_FollowCharacterId = char_id;
    g_FollowCharacterDx = dx;
    g_FollowCharacterDy = dy;
    g_FollowCharacterHorz = horz;
    g_FollowCharacterVert = vert;

    g_FollowCharacter = engine->GetCharacter(char_id);
}

int GetFlashlightFollowCharacter()
{
    return g_FollowCharacterId;
}

int GetFlashlightCharacterDX()
{
    return g_FollowCharacterDx;
}

int GetFlashlightCharacterDY()
{
    return g_FollowCharacterDy;
}

int GetFlashlightCharacterHorz()
{
    return g_FollowCharacterHorz;
}

int GetFlashlightCharacterVert()
{
    return g_FollowCharacterVert;
}

void SetFlashlightMask(int SpriteSlot)
{
    // Not implemented.
}

int GetFlashlightMask()
{
    return 0;
}

void AGS_EngineStartup(IAGSEngine *engine_api)
{
    engine = engine_api;

    if (engine->version < 13)
        engine->AbortGame("Engine interface is too old, need newer version of AGS.");

    Character_GetX = (SCAPI_CHARACTER_GETX)engine->GetScriptFunctionAddress("Character::get_X");
    Character_GetY = (SCAPI_CHARACTER_GETY)engine->GetScriptFunctionAddress("Character::get_Y");
    Character_GetLoop = (SCAPI_CHARACTER_GETLOOP)engine->GetScriptFunctionAddress("Character::get_Loop");

    engine->RegisterScriptFunction("SetFlashlightTint", (void *)&SetFlashlightTint);
    engine->RegisterScriptFunction("GetFlashlightTintRed", (void *)&GetFlashlightTintRed);
    engine->RegisterScriptFunction("GetFlashlightTintGreen", (void *)&GetFlashlightTintGreen);
    engine->RegisterScriptFunction("GetFlashlightTintBlue", (void *)&GetFlashlightTintBlue);

    engine->RegisterScriptFunction("GetFlashlightMinLightLevel", (void *)&GetFlashlightMinLightLevel);
    engine->RegisterScriptFunction("GetFlashlightMaxLightLevel", (void *)&GetFlashlightMaxLightLevel);

    engine->RegisterScriptFunction("SetFlashlightDarkness", (void *)&SetFlashlightDarkness);
    engine->RegisterScriptFunction("GetFlashlightDarkness", (void *)&GetFlashlightDarkness);
    engine->RegisterScriptFunction("SetFlashlightDarknessSize", (void *)&SetFlashlightDarknessSize);
    engine->RegisterScriptFunction("GetFlashlightDarknessSize", (void *)&GetFlashlightDarknessSize);

    engine->RegisterScriptFunction("SetFlashlightBrightness", (void *)&SetFlashlightBrightness);
    engine->RegisterScriptFunction("GetFlashlightBrightness", (void *)&GetFlashlightBrightness);
    engine->RegisterScriptFunction("SetFlashlightBrightnessSize", (void *)&SetFlashlightBrightnessSize);
    engine->RegisterScriptFunction("GetFlashlightBrightnessSize", (void *)&GetFlashlightBrightnessSize);

    engine->RegisterScriptFunction("SetFlashlightPosition", (void *)&SetFlashlightPosition);
    engine->RegisterScriptFunction("GetFlashlightPositionX", (void *)&GetFlashlightPositionX);
    engine->RegisterScriptFunction("GetFlashlightPositionY", (void *)&GetFlashlightPositionY);


    engine->RegisterScriptFunction("SetFlashlightFollowMouse", (void *)&SetFlashlightFollowMouse);
    engine->RegisterScriptFunction("GetFlashlightFollowMouse", (void *)&GetFlashlightFollowMouse);

    engine->RegisterScriptFunction("SetFlashlightFollowCharacter", (void *)&SetFlashlightFollowCharacter);
    engine->RegisterScriptFunction("GetFlashlightFollowCharacter", (void *)&GetFlashlightFollowCharacter);
    engine->RegisterScriptFunction("GetFlashlightCharacterDX", (void *)&GetFlashlightCharacterDX);
    engine->RegisterScriptFunction("GetFlashlightCharacterDY", (void *)&GetFlashlightCharacterDY);
    engine->RegisterScriptFunction("GetFlashlightCharacterHorz", (void *)&GetFlashlightCharacterHorz);
    engine->RegisterScriptFunction("GetFlashlightCharacterVert", (void *)&GetFlashlightCharacterVert);

    engine->RegisterScriptFunction("SetFlashlightMask", (void *)&SetFlashlightMask);
    engine->RegisterScriptFunction("GetFlashlightMask", (void *)&GetFlashlightMask);

    engine->RequestEventHook(AGSE_PREGUIDRAW);
    engine->RequestEventHook(AGSE_PRESCREENDRAW);
    engine->RequestEventHook(AGSE_SAVEGAME);
    engine->RequestEventHook(AGSE_RESTOREGAME);
}

void AGS_EngineShutdown() {}

intptr_t AGS_EngineOnEvent(int event, intptr_t data)
{
    if (event == AGSE_PREGUIDRAW)
    {
        Update();
    }
    else if (event == AGSE_RESTOREGAME)
    {
        RestoreGame(data);
    }
    else if (event == AGSE_SAVEGAME)
    {
        SaveGame(data);
    }
    else if (event == AGSE_PRESCREENDRAW)
    {
        // Get screen size once here.
        engine->GetScreenDimensions(&screen_width, &screen_height, &screen_color_depth);
        engine->UnrequestEventHook(AGSE_PRESCREENDRAW);

        // Only 16 bit color depth is supported.
        if (screen_color_depth != 16)
        {
            engine->UnrequestEventHook(AGSE_PREGUIDRAW);
            engine->UnrequestEventHook(AGSE_PRESCREENDRAW);
            engine->UnrequestEventHook(AGSE_SAVEGAME);
            engine->UnrequestEventHook(AGSE_RESTOREGAME);
        }
    }

    return 0;
}

int AGS_EngineDebugHook(const char * /*script_name*/, int /*line_num*/, int /*reserved*/)
{
    return 0;
}

void AGS_EngineInitGfx(const char *driver_id, void *data) {}

int AGS_PluginV2()
{
    return 1;
}


#if (AGS_PLATFORM_OS_WINDOWS) && !defined(BUILTIN_PLUGINS)

// ********************************************
// ***********  Editor Interface  *************
// ********************************************

const char *scriptHeader =
    "import void SetFlashlightTint(int RedTint, int GreenTint, int BlueTint);\r\n"
    "import int GetFlashlightTintRed();\r\n"
    "import int GetFlashlightTintGreen();\r\n"
    "import int GetFlashlightTintBlue();\r\n"
    "import int GetFlashlightMinLightLevel();\r\n"
    "import int GetFlashlightMaxLightLevel();\r\n"
    "import void SetFlashlightDarkness(int LightLevel);\r\n"
    "import int GetFlashlightDarkness();\r\n"
    "import void SetFlashlightDarknessSize(int Size);\r\n"
    "import int GetFlashlightDarknessSize();\r\n"
    "import void SetFlashlightBrightness(int LightLevel);\r\n"
    "import int GetFlashlightBrightness();\r\n"
    "import void SetFlashlightBrightnessSize(int Size);\r\n"
    "import int GetFlashlightBrightnessSize();\r\n"
    "import void SetFlashlightPosition(int X, int Y);\r\n"
    "import int GetFlashlightPositionX();\r\n"
    "import int GetFlashlightPositionY();\r\n"
    "import void SetFlashlightFollowMouse(int OnOff);\r\n"
    "import int GetFlashlightFollowMouse ();\r\n"
    "import void SetFlashlightFollowCharacter(int CharacterId, int dx, int dy, int horz, int vert);\r\n"
    "import int GetFlashlightFollowCharacter();\r\n"
    "import int GetFlashlightCharacterDX();\r\n"
    "import int GetFlashlightCharacterDY();\r\n"
    "import int GetFlashlightCharacterHorz();\r\n"
    "import int GetFlashlightCharacterVert();\r\n";


IAGSEditor *editor;


LPCSTR AGS_GetPluginName(void)
{
    return "Flashlight plugin recreation";
}

int AGS_EditorStartup(IAGSEditor *lpEditor)
{
    // User has checked the plugin to use it in their game

    // If it's an earlier version than what we need, abort.
    if (lpEditor->version < 1)
        return -1;

    editor = lpEditor;
    editor->RegisterScriptHeader(scriptHeader);

    // Return 0 to indicate success
    return 0;
}

void AGS_EditorShutdown()
{
    // User has un-checked the plugin from their game
    editor->UnregisterScriptHeader(scriptHeader);
}

void AGS_EditorProperties(HWND parent)
{
    // User has chosen to view the Properties of the plugin
    // We could load up an options dialog or something here instead
    MessageBoxA(parent, "Flashlight plugin recreation by JJS", "About", MB_OK | MB_ICONINFORMATION);
}

int AGS_EditorSaveGame(char *buffer, int bufsize)
{
    // We don't want to save any persistent data
    return 0;
}

void AGS_EditorLoadGame(char *buffer, int bufsize)
{
    // Nothing to load for this plugin
}

#endif


#if defined(BUILTIN_PLUGINS)
} // namespace agsflashlight
#endif
