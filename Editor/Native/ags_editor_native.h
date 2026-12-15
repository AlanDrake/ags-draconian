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
// ags_editor_native: the C library that both editors call for what the C++ code of Common and Tools/data does
// (images, sprite files, the conversion of an imported sprite). The names and the signatures are those of
// ags-for-mac's libagsnative where the meaning is the same.
//
// Conventions
//  - Strings are UTF-8 and end with a zero.
//  - A function that returns int gives AGSN_OK (0) or a negative AGSN_E_*; one that returns a handle gives NULL
//    on failure. agsn_last_error() then says why: the text is the calling thread's, and it stays valid until
//    that thread calls another function of the library.
//  - A handle is opaque; the caller owns it and releases it with its *_free or *_close, which take NULL.
//  - Pixels and palettes are copied into the caller's buffers, rows a stride apart; a buffer's size is checked.
//    Pixels that the caller gives are read as height rows, stride bytes apart, from the pointer: the caller answers
//    for the buffer holding them (there is no size to check). The library keeps no pointer that the caller gave it
//    after the call returns.
//  - 32-bit pixels are A8R8G8B8: in memory the bytes B, G, R, A.
//  - Every function takes one lock of the whole process (Common is not thread-safe): calls from several
//    threads are safe and run one after another. No C++ exception leaves the library.
//
//=============================================================================
#pragma once

// The header is C, so are its includes
#include <stddef.h> // NOLINT(modernize-deprecated-headers)
#include <stdint.h> // NOLINT(modernize-deprecated-headers)

#if defined(_WIN32)
#if defined(AGSN_BUILDING_LIBRARY)
#define AGSN_API __declspec(dllexport)
#else
#define AGSN_API __declspec(dllimport)
#endif
#elif defined(AGSN_BUILDING_LIBRARY)
#define AGSN_API __attribute__((visibility("default")))
#else
#define AGSN_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

// The interface is C: C names, typedef structs, the names of ags-for-mac's libagsnative
// NOLINTBEGIN(readability-identifier-naming, modernize-use-using)

// The version of this interface; a change that breaks a caller raises it
#define AGSN_API_VERSION 1

    enum agsn_result
    {
        AGSN_OK = 0,
        AGSN_E_INVALID_ARG = -1,      // a null pointer, a negative size, an unknown format or value
        AGSN_E_IO = -2,               // a file that cannot be opened, read or written
        AGSN_E_FORMAT = -3,           // a file or data that the library cannot read
        AGSN_E_BUFFER_TOO_SMALL = -4, // the caller's buffer
        AGSN_E_UNSUPPORTED = -5,      // a valid request that the library cannot do
        AGSN_E_INTERNAL = -6          // out of memory, or a defect of the library
    };

    // Pixel formats; the meaning of AGS::Common::PixelFormat, the order in memory is little-endian
    enum agsn_pixel_format
    {
        AGSN_PXFMT_UNDEFINED = 0,
        AGSN_PXFMT_INDEXED8 = 1, // a palette index per byte
        AGSN_PXFMT_R5G5B5 = 2,   // 15-bit
        AGSN_PXFMT_R5G6B5 = 3,   // 16-bit
        AGSN_PXFMT_R8G8B8 = 4,   // 24-bit, the bytes B, G, R
        AGSN_PXFMT_A8R8G8B8 = 5, // 32-bit, the bytes B, G, R, A
        AGSN_PXFMT_INDEXED1 = 6, // 1-bit palette index, eight pixels per byte, the first in the highest bit
        AGSN_PXFMT_INDEXED4 = 7  // 4-bit palette index, two pixels per byte, the first in the high half
    };

    // A palette entry, 8 bits a channel
    typedef struct agsn_rgba
    {
        uint8_t r, g, b, a;
    } agsn_rgba;

    //-----------------------------------------------------------------------------
    // The library
    //-----------------------------------------------------------------------------

    // AGSN_API_VERSION of the library that answers
    AGSN_API int agsn_api_version(void);
    // The version of AGS that the library was built from, as "4.00.00.34"; the library owns the text
    AGSN_API const char *agsn_ags_version(void);
    // Why the calling thread's last call failed; "" when it did not. The library owns the text, which is valid
    // until the thread's next call (this function aside)
    AGSN_API const char *agsn_last_error(void);
    // For the library's own tests: raises an exception inside a call, which must come back as an error, never
    // leave the library. kind: 1 std::runtime_error, 2 std::bad_alloc, 3 a value that is no std::exception,
    // 4 quit() of Common. Returns AGSN_E_INTERNAL, or AGSN_E_INVALID_ARG for another kind.
    AGSN_API int agsn_test_throw(int32_t kind);

    //-----------------------------------------------------------------------------
    // Images (BMP, PCX, PNG through Common/gfx/image_file)
    //-----------------------------------------------------------------------------

    typedef struct agsn_image agsn_image;

    typedef struct agsn_image_info
    {
        int32_t width;
        int32_t height;
        int32_t format;        // agsn_pixel_format of the pixels
        int32_t source_format; // agsn_pixel_format that the file held (a 4-bit file is loaded as INDEXED8)
        int32_t source_bits;   // bits per pixel in the file: 1, 4, 8, 15, 16, 24 or 32
    } agsn_image_info;

    // Loads an image file; the extension tells the format (.bmp, .pcx, .png). An indexed image has the file's
    // palette (BMP and PCX give it alpha 0, as Common's readers do). The caller owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_image_load(const char *path);
    // Makes an image of the caller's pixels: rows stride bytes apart, a format of agsn_pixel_format (1 to 7). An
    // indexed image takes palette_count entries of palette (0 to 256, palette may be NULL with 0); the others are
    // transparent black, as the editor fills a short palette of a BMP. The caller owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_image_create(int32_t width, int32_t height, int32_t format, const uint8_t *pixels,
                                           size_t stride, const agsn_rgba *palette, int32_t palette_count);
    AGSN_API void agsn_image_free(agsn_image *image);
    AGSN_API int agsn_image_get_info(const agsn_image *image, agsn_image_info *info);
    // Copies the rows into dst, dst_stride bytes apart; dst_stride is at least a row's bytes, and dst_size at least
    // dst_stride * (height - 1) plus a row's bytes
    AGSN_API int agsn_image_copy_pixels(const agsn_image *image, uint8_t *dst, size_t dst_size, size_t dst_stride);
    // Copies the 256 entries of the palette (an image that is not indexed has a palette of zeros)
    AGSN_API int agsn_image_copy_palette(const agsn_image *image, agsn_rgba *palette256);
    // Copies the pixels as A8R8G8B8 into dst (width * 4 bytes a row, rows dst_stride bytes apart): an indexed
    // image through palette256 (the image's own palette when NULL), its index 0 with alpha 0 and the others with
    // 255; a 15-, 16- or 24-bit image with its mask color (magenta) at alpha 0 and the others at 255; a 32-bit
    // image as it is
    AGSN_API int agsn_image_copy_argb(const agsn_image *image, const agsn_rgba *palette256, uint8_t *dst,
                                      size_t dst_size, size_t dst_stride);
    // Saves pixel rows (src_stride bytes apart) to path; the extension tells the format. The pixels are INDEXED8,
    // R5G6B5, R8G8B8 or A8R8G8B8; palette256 is needed for INDEXED8 and not read otherwise; skip_alpha writes a
    // 32-bit image without its alpha
    AGSN_API int agsn_image_save(const char *path, int32_t width, int32_t height, int32_t format, const uint8_t *pixels,
                                 size_t src_stride, const agsn_rgba *palette256, int32_t skip_alpha);

    //-----------------------------------------------------------------------------
    // Sprite files (acsprset.spr and sprindex.dat through Common/gfx/sprite_file)
    //-----------------------------------------------------------------------------

    typedef struct agsn_sprite_file agsn_sprite_file;

    typedef struct agsn_sprite_info
    {
        int32_t exists; // nonzero when the slot holds a sprite
        int32_t width;
        int32_t height;
        int32_t bytes_per_pixel; // 1 (an index of the game's palette), 2 (R5G6B5) or 4 (A8R8G8B8)
    } agsn_sprite_info;

    // Opens a sprite file; index_path (sprindex.dat) is optional and saves reading every slot's header. On Windows
    // the file is held: no other program can write into it until agsn_spritefile_close; one that another program
    // has open for writing is opened without the hold. The caller owns the handle (agsn_spritefile_close).
    AGSN_API agsn_sprite_file *agsn_spritefile_open(const char *sprite_path, const char *index_path);
    AGSN_API void agsn_spritefile_close(agsn_sprite_file *file);
    // The highest slot number, -1 when the file has no slot. An invalid handle gives AGSN_E_INVALID_ARG, the same
    // -1: agsn_last_error() tells them apart
    AGSN_API int32_t agsn_spritefile_get_topmost(const agsn_sprite_file *file);
    // The number of slots that hold a sprite, or a negative AGSN_E_*
    AGSN_API int32_t agsn_spritefile_get_count(const agsn_sprite_file *file);
    // The file's storage flags and compression (AGS::Common::SpriteStorage, SpriteCompression), or a negative AGSN_E_*
    AGSN_API int32_t agsn_spritefile_get_store_flags(const agsn_sprite_file *file);
    AGSN_API int32_t agsn_spritefile_get_compression(const agsn_sprite_file *file);
    // A slot's size, from the index or the slot's header: no sprite is decoded. A slot past the topmost is empty.
    AGSN_API int agsn_spritefile_get_info(const agsn_sprite_file *file, int32_t index, agsn_sprite_info *info);
    // Loads a slot as an image in its own format (8-bit sprites have no palette of their own: they index the game's).
    // NULL on failure, and NULL with agsn_last_error() "" for an empty slot or one past the topmost. The caller
    // owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_spritefile_load(agsn_sprite_file *file, int32_t index);

    typedef struct agsn_sprite_writer agsn_sprite_writer;

    // Creates (or replaces) a sprite file and starts it; slots are written from 0 up. store_flags: SpriteStorage
    // (0 or 1); compression: SpriteCompression (0 none, 1 RLE, 2 LZW, 3 deflate). The caller owns the writer
    // (agsn_spritewriter_free).
    AGSN_API agsn_sprite_writer *agsn_spritewriter_create(const char *path, int32_t store_flags, int32_t compression);
    // Writes the next slot from pixel rows stride bytes apart: INDEXED8, R5G6B5 or A8R8G8B8, at most 32767 a side
    AGSN_API int agsn_spritewriter_write_image(agsn_sprite_writer *writer, int32_t width, int32_t height,
                                               int32_t format, const uint8_t *pixels, size_t stride);
    AGSN_API int agsn_spritewriter_write_empty(agsn_sprite_writer *writer);
    // Writes the next slot as a copy of slot index of an open file, without decoding it: an empty slot, or one past
    // the source's topmost, is written empty; a slot that cannot be read is an error, and nothing is written
    AGSN_API int agsn_spritewriter_copy_from(agsn_sprite_writer *writer, agsn_sprite_file *source, int32_t index);
    // Ends the file and closes it; writes the index (sprindex.dat) to index_path too when it is not NULL. No slot
    // can be written after it.
    AGSN_API int agsn_spritewriter_finish(agsn_sprite_writer *writer, const char *index_path);
    // Frees the writer; a file that agsn_spritewriter_finish did not end is closed as it is, without its last slot
    // number
    AGSN_API void agsn_spritewriter_free(agsn_sprite_writer *writer);

    //-----------------------------------------------------------------------------
    // The conversion of an imported sprite (DataUtil::ConvertSpriteForGame of Tools/data/sprite_utils)
    //-----------------------------------------------------------------------------

    // The values of AGS.Types.SpriteImportTransparency
    enum agsn_sprite_transparency
    {
        AGSN_TRANSPARENCY_PALETTE_INDEX0 = 0, // index 0 of an indexed image, the mask color of the others
        AGSN_TRANSPARENCY_TOP_LEFT = 1,       // the color of the corner pixel
        AGSN_TRANSPARENCY_BOTTOM_LEFT = 2,
        AGSN_TRANSPARENCY_TOP_RIGHT = 3,
        AGSN_TRANSPARENCY_BOTTOM_RIGHT = 4,
        AGSN_TRANSPARENCY_LEAVE_AS_IS = 5,
        AGSN_TRANSPARENCY_NONE = 6,         // no pixel is transparent
        AGSN_TRANSPARENCY_PALETTE_INDEX = 7 // transparent_index of an indexed image
    };

    typedef struct agsn_sprite_import
    {
        int32_t game_color_depth; // the game's, in bits: 8, 16 or 32
        // 0: the game's; 8: an 8-bit sprite in a 16- or 32-bit game (SpriteImportColorDepth)
        int32_t target_color_depth;
        int32_t transparency;          // agsn_sprite_transparency
        int32_t transparent_index;     // 0 to 255, for AGSN_TRANSPARENCY_PALETTE_INDEX
        int32_t remap_to_game_palette; // an indexed image's colors to the nearest of the palette's (an 8-bit game)
        int32_t remap_to_room_palette; // the same, with the background slots of room_palette too
        int32_t import_alpha;          // keep the image's alpha channel (a 32-bit game)
    } agsn_sprite_import;

    // Converts an image for the game as the editor imports a sprite: a new image in the game's format (or 8-bit,
    // see target_color_depth). game_palette: the game's 256 colors, NULL for black; palette_uses: 256 values of
    // PaletteColorType (0 game-wide, 1 locked, 2 background), NULL for all game-wide; room_palette: the 256 colors
    // of the room whose background slots are merged into the game's palette, or NULL. The source's palette is read
    // for an indexed source. An 8-bit result carries the palette that the game draws it with: game_palette, with
    // room_palette's background slots when given. The caller owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_sprite_convert(const agsn_image *source, const agsn_sprite_import *options,
                                             const agsn_rgba *game_palette, const uint8_t *palette_uses,
                                             const agsn_rgba *room_palette);

    //-----------------------------------------------------------------------------
    // The game that the fonts and GUIs are drawn for
    //-----------------------------------------------------------------------------

    // Sets up the game: its project folder, where the font files are looked for (and in its Fonts folder), its
    // color depth in bits (8, 16 or 32), whether TTF text is anti-aliased (in a 32-bit game), whether GUI controls
    // clip their contents, and its 256 colors (NULL for black), with which an 8-bit game draws. Can be called again:
    // every font is unloaded then and must be set again. The library keeps no sprite between calls.
    AGSN_API int agsn_game_setup(const char *project_dir, int32_t color_depth, int32_t antialias_fonts,
                                 int32_t clip_gui_controls, const agsn_rgba *palette256);

    //-----------------------------------------------------------------------------
    // Fonts (Common/font through the editor's drawing, Editor/Native/editor_drawing)
    //-----------------------------------------------------------------------------

    // The values of AGS.Types.FontHeightDefinition
    enum agsn_font_height
    {
        AGSN_FONT_HEIGHT_NOMINAL = 0,
        AGSN_FONT_HEIGHT_PIXEL = 1,
        AGSN_FONT_HEIGHT_CUSTOM = 2
    };

    // The values of AGS.Types.FontOutlineStyle
    enum agsn_font_outline
    {
        AGSN_FONT_OUTLINE_NONE = 0,
        AGSN_FONT_OUTLINE_AUTOMATIC = 1,
        AGSN_FONT_OUTLINE_FONT = 2
    };

    // A game font, as AGS.Types.Font gives it
    typedef struct agsn_font_info
    {
        int32_t point_size; // 0: the font's own size times size_multiplier
        int32_t size_multiplier;
        int32_t vertical_offset;
        int32_t line_spacing; // 0: the font's height
        int32_t character_spacing;
        int32_t height_defined_by;  // agsn_font_height
        int32_t outline_style;      // agsn_font_outline
        int32_t outline_font;       // the outline's font, for AGSN_FONT_OUTLINE_FONT
        int32_t auto_outline_style; // 0 squared, 1 rounded (AGS.Types.FontAutoOutlineStyle)
        int32_t auto_outline_thickness;
    } agsn_font_info;

    typedef struct agsn_font_metrics
    {
        int32_t real_height;                             // the height of the font's glyphs
        int32_t line_spacing;                            // the distance of two lines
        int32_t topmost_char;                            // the highest character code
        int32_t bbox_x, bbox_y, bbox_width, bbox_height; // the box of every glyph, from the pen's position
        int32_t is_bitmap_font;                          // nonzero for a WFN font
        char name[128]; // the font's name, UTF-8, cut at a character to fit with its zero
    } agsn_font_metrics;

    // Sets the font of a number (0 to 1023): its file, in the project folder or its Fonts folder, and its settings.
    // The font is loaded again when its file, size or height definition changed, or when force_reload; otherwise only
    // its other settings change. A file that does not exist is AGSN_E_IO, one that no renderer takes AGSN_E_FORMAT,
    // and the number is no font then. Needs agsn_game_setup.
    AGSN_API int agsn_font_set(int32_t number, const char *file_name, const agsn_font_info *info, int32_t force_reload);
    // Unloads the font of a number, which is no font then until it is set again
    AGSN_API int agsn_font_unload(int32_t number);
    AGSN_API int agsn_font_get_metrics(int32_t number, agsn_font_metrics *metrics);
    // The character codes that the font has a glyph for: *count is their number; codes, which may be NULL, takes
    // capacity of them (AGSN_E_BUFFER_TOO_SMALL when there are more)
    AGSN_API int agsn_font_get_char_codes(int32_t number, int32_t *codes, int32_t capacity, int32_t *count);
    // The point size that gives a TTF file's font the pixel height (the file in the project folder or its Fonts
    // folder): AGSN_E_FORMAT when it is no TTF font. Needs agsn_game_setup.
    AGSN_API int agsn_font_find_ttf_size(const char *file_name, int32_t pixel_height, int32_t *point_size);

    // The cells of the font table
    typedef struct agsn_font_table
    {
        int32_t draw_x, draw_y; // where the first cell is
        int32_t cell_width, cell_height;
        int32_t cell_space_x, cell_space_y; // the space between the cells
        int32_t columns, rows;
        int32_t first_cell;       // the character (or valid character) of the first cell
        int32_t only_valid_chars; // the characters that the font has, not every code up to the topmost
    } agsn_font_table;

    // Where the text of the text preview is
    typedef struct agsn_font_text
    {
        int32_t width, height;  // the image's size
        int32_t text_x, text_y; // where the text starts
        int32_t max_width;      // where the lines wrap
        int32_t right_to_left;
        int32_t outline; // draw the font's outline, if it has one
    } agsn_font_text;

    // Draws the font's characters in a table, as the editor's font pane shows it at scale 1: an A8R8G8B8 image,
    // opaque, the characters in color 15 of the game's palette on its color 0 (a WFN font of shaded glyphs: grey on
    // black). The caller owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_font_draw_table(int32_t number, const agsn_font_table *table);
    // Draws a UTF-8 text with the font, as the editor's font preview shows it at scale 1: an A8R8G8B8 image, opaque,
    // white on black with a dark grey outline (an 8-bit game's text: colors 15 and 8 of its palette on 0). "\r\n"
    // ends a line as "\n" does; bad UTF-8 draws as the engine draws it. The caller owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_font_draw_text(int32_t number, const char *text, const agsn_font_text *layout);

    //-----------------------------------------------------------------------------
    // The GUI preview
    //-----------------------------------------------------------------------------

    // A GUI, as ConvertGUIToBinaryFormat takes it from AGS.Types.NormalGUI or TextWindowGUI
    typedef struct agsn_gui
    {
        int32_t is_text_window;
        int32_t x, y, width, height; // a text window: its EditorWidth and EditorHeight
        int32_t clickable, visible, popup_y, popup_style, z_order;
        int32_t opacity;  // 0 to 255
        int32_t fg_color; // the border color of a normal GUI, the text color of a text window
        int32_t padding;  // a text window's
        int32_t bg_color, bg_image;
    } agsn_gui;

    enum agsn_gui_control_type
    {
        AGSN_GUI_BUTTON = 0,
        AGSN_GUI_LABEL = 1,
        AGSN_GUI_TEXTBOX = 2,
        AGSN_GUI_LISTBOX = 3,
        AGSN_GUI_SLIDER = 4,
        AGSN_GUI_INVWINDOW = 5,
        AGSN_GUI_TEXTWINDOWEDGE = 6
    };

    // The values of AGS.Types.ButtonColorStyle
    enum agsn_button_color_style
    {
        AGSN_BUTTON_COLORS_DEFAULT = 0,
        AGSN_BUTTON_COLORS_DYNAMIC = 1,
        AGSN_BUTTON_COLORS_DYNAMIC_FLAT = 2
    };

    // A control; the fields that its type does not have are not read
    typedef struct agsn_gui_control
    {
        int32_t type; // agsn_gui_control_type
        int32_t id, z_order, x, y, width, height;
        int32_t solid_background, show_border, back_color, border_color, border_width, padding_x, padding_y;
        int32_t font, text_color, text_outline_color, text_alignment;     // text_alignment: AGS.Types.FrameAlignment
        int32_t wrap_text, clip_image;                                    // a button's
        int32_t image, mouseover_image, pushed_image, border_shade_color; // a button's (a text window edge: image)
        int32_t mouseover_back_color, pushed_back_color, mouseover_border_color, pushed_border_color;
        int32_t mouseover_text_color, pushed_text_color, color_style;            // color_style: agsn_button_color_style
        int32_t selected_text_color, selected_bg_color, show_arrows, translated; // a list box's
        int32_t min_value, max_value, value, handle_image, handle_offset, handle_color, bg_image; // a slider's
        int32_t item_width, item_height, character_id; // an inventory window's
        const char *text; // a button's or a label's, UTF-8 as the project has it ("\n" and the other escapes), or NULL
    } agsn_gui_control;

    // A sprite that the GUI shows: its number and its image (INDEXED8, R5G6B5 or A8R8G8B8, of the game's palette)
    typedef struct agsn_gui_sprite
    {
        int32_t number;
        const agsn_image *image;
    } agsn_gui_sprite;

    // Draws a GUI and its controls as the editor's GUI pane shows them at scale 1, before its magenta background: an
    // A8R8G8B8 image with alpha. sprites are the sprites that the GUI and its controls show, as the front end holds
    // them (a sprite that is not saved yet too). Where Common's GUI code draws a sprite without asking whether the set
    // has it (a slider's background image), a number that sprites lack is drawn as sprite 0, and as nothing when they
    // lack that too; elsewhere a missing sprite is not drawn. highlight_control is a control's index or -1;
    // control_opacity (0 to 255) is the controls'. Every font that a control uses, and its outline font, must be set.
    // The library keeps none of the sprites. The caller owns the image (agsn_image_free).
    AGSN_API agsn_image *agsn_gui_draw(const agsn_gui *gui, const agsn_gui_control *controls, int32_t control_count,
                                       const agsn_gui_sprite *sprites, int32_t sprite_count, int32_t highlight_control,
                                       int32_t control_opacity);


// NOLINTEND(readability-identifier-naming, modernize-use-using)
#ifdef __cplusplus
}
#endif
