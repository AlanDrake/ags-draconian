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
// What the editors draw with the game's fonts and sprites: the font table, the text preview, a GUI's preview. Each
// function gives a bitmap; the C++/CLI bridge (AGS.Native) puts it on its window's DC, ags_editor_native returns it
// as an image. Both are hosts of this code and of Common's GUI code (acgui_agsnative.cpp): each defines the game,
// its palette and its sprites below.
//
//=============================================================================
#pragma once

#include <memory>
#include <vector>

#include "game/game_def.h"
#include "gfx/bitmap.h"
#include "gfx/sprite_cache.h"
#include "gui/guilistbox.h"
#include "gui/guimain.h"
#include "gui/guitextbox.h"
#include "util/string.h"

// The game whose fonts and settings the drawing uses (its BytesPerPixel, Options, Fonts and FontCount)
extern GameDef thisgame;
// The palette of an 8-bit game, which 8-bit drawings are shown through
extern RGB *palette;
// The sprites that GUIs show
extern AGS::Common::SpriteCache spriteset;

// The sprite of a number, or sprite 0 when the set has no sprite of that number
AGS::Common::Bitmap *GetSprite(int spnr);

// Loads the font of the number as thisgame.Fonts has it; false when no renderer takes its file
bool ReloadFont(int curFont);
// The nominal height of a TTF file's font of the given pixel height; false when the file is no TTF font
bool MeasureFontHeight(const AGS::Common::String &filename, int pixel_height, int &formal_height);
// Gives the font of the number a new definition: loads it again when its file, size, size multiplier or flags
// changed, or when force_reload; otherwise only the other fields change. False when the font could not be loaded.
bool UpdateFont(int font, const FontDef &font_def, bool force_reload);

// Where the font table's cells are
struct FontTableLayout
{
    int DrawX = 0, DrawY = 0;           // where the first cell is
    int CellWidth = 0, CellHeight = 0;  // a cell's size
    int CellSpaceX = 0, CellSpaceY = 0; // the space between the cells
    int Columns = 0, Rows = 0;          // the cells of the table
    int FirstCell = 0;                  // the character of the first cell
};
// Draws the characters of a font in a table: an 8-bit bitmap (black background, the text color 15) or, for a WFN
// font of shaded glyphs, a 32-bit one. Null when the font cannot be loaded or the layout is empty.
std::unique_ptr<AGS::Common::Bitmap> DrawFontTable(int font, bool only_valid_chars, const FontTableLayout &layout);
// Where the text preview's text is
struct FontTextLayout
{
    int Width = 0, Height = 0; // the bitmap's size
    int TextX = 0, TextY = 0;  // where the text starts
    int MaxWidth = 0;          // the width at which the lines wrap
    int FrameHeight = 0;       // the height of the text's frame
    bool RightToLeft = false;
    bool UseOutline = false; // draw the font's outline, if it has one
};
// Draws a text with a font: white on black, with a dark grey outline when UseOutline and the font has one, wrapped
// at MaxWidth; an 8-bit bitmap, or a 32-bit one for a WFN font or an anti-aliased TTF one. Null when the font number
// is unknown or the size is empty.
std::unique_ptr<AGS::Common::Bitmap> DrawFontText(const AGS::Common::String &text, int font,
                                                  const FontTextLayout &layout);

// Sets up Common's GUI code for drawing a preview of the game's GUIs: the versions, the color depth, the sprites
void PrepareGUIDrawing();
// Gives the list boxes and the text boxes of a GUI preview their sample contents
void SetPreviewContents(std::vector<AGS::Common::GUIListBox> &list_boxes,
                        std::vector<AGS::Common::GUITextBox> &text_boxes);
// Draws a GUI and its controls, the controls with the given opacity (0 to 255): a 32-bit bitmap with alpha, null for
// a GUI without size
std::unique_ptr<AGS::Common::Bitmap> DrawGUIImage(AGS::Common::GUIMain &gui, int control_alpha);
