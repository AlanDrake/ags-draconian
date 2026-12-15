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
#include <algorithm>
#include <memory>

#include "agsn_internal.h"
#include "data/game_utils.h"
#include "data/sprite_utils.h"

using AGS::Common::Error;
using AGS::Common::HError;
using AGS::Common::Palette;
using AGS::Common::PixelBuffer;
using AGS::Common::PixelFormat;
using AGS::Common::PixelFormatIndexed;
using AGS::DataUtil::ConvertSpriteForGame;
using AGS::DataUtil::GameColorDepth;
using AGS::DataUtil::GameColorSettings;
using AGS::DataUtil::MergePalettes;
using AGS::DataUtil::PaletteColorType;
using AGS::DataUtil::RoomPaletteCache;
using AGS::DataUtil::SpriteData;
using AGS::DataUtil::SpriteImportTransparency;
using AGS::DataUtil::kPaletteColorType_Background;
using AGS::DataUtil::kSpriteImport_PaletteIndex;
using AGS::DataUtil::kSpriteImport_PaletteIndex0;
using AgsNative::GuardHandle;
using AgsNative::PaletteFromApi;
using AgsNative::Require;

extern "C"
{
    AGSN_API agsn_image *agsn_sprite_convert(const agsn_image *source, const agsn_sprite_import *options,
                                             const agsn_rgba *game_palette, const uint8_t *palette_uses,
                                             const agsn_rgba *room_palette)
    {
        return GuardHandle(
            [=]() -> agsn_image *
            {
                Require(source != nullptr, "No source image.");
                Require(options != nullptr, "No import options.");
                const int game_depth = options->game_color_depth;
                Require(game_depth == 8 || game_depth == 16 || game_depth == 32,
                        "The game's color depth is 8, 16 or 32.");
                Require(options->target_color_depth == 0 || options->target_color_depth == 8 ||
                            options->target_color_depth == game_depth,
                        "The target color depth is 0 (the game's) or 8.");
                Require(options->transparency >= kSpriteImport_PaletteIndex0 &&
                            options->transparency <= kSpriteImport_PaletteIndex,
                        "Unknown transparency.");
                Require(options->transparent_index >= 0 && options->transparent_index < 256,
                        "The transparent index is 0 to 255.");
                const PixelFormat source_format = source->Pixels.GetFormat();
                // An 8-bit sprite of a 16- or 32-bit game: the editor keeps its indices and does not remap them, which is
                // the conversion of an 8-bit game without the remap. A deeper image would have to be reduced to the
                // palette, which the editor does with whatever palette Allegro last had.
                const bool keep_8bit = options->target_color_depth == 8 && game_depth > 8;
                if (keep_8bit && !PixelFormatIndexed(source_format))
                    throw Error(AGSN_E_UNSUPPORTED,
                                "Only an indexed image can be imported as an 8-bit sprite of a %d-bit game.",
                                game_depth);

                GameColorSettings colors;
                colors.ColorDepth = static_cast<GameColorDepth>((keep_8bit ? 8 : game_depth) / 8);
                if (game_palette)
                    PaletteFromApi(game_palette, colors.Palette);
                for (size_t i = 0; palette_uses && i < colors.PalUses.size(); ++i)
                {
                    Require(palette_uses[i] <= kPaletteColorType_Background, "Unknown palette use.");
                    colors.PalUses[i] = static_cast<PaletteColorType>(palette_uses[i]);
                }

                SpriteData sprite;
                sprite.TransparentColor = static_cast<SpriteImportTransparency>(options->transparency);
                sprite.TransparentColorIndex = options->transparent_index;
                sprite.RemapToGamePalette = !keep_8bit && options->remap_to_game_palette != 0;
                sprite.RemapToRoomPalette = !keep_8bit && options->remap_to_room_palette != 0;
                sprite.ImportAlphaChannel = options->import_alpha != 0;
                // ConvertSpriteForGame merges the palette of the room that the sprite is locked to, found in a cache
                RoomPaletteCache rooms;
                if (room_palette)
                {
                    auto palette = std::make_unique<Palette>();
                    PaletteFromApi(room_palette, *palette);
                    rooms[0] = std::move(palette);
                    sprite.ColorsLockedToRoom = 0;
                }

                // ConvertSpriteForGame may change the pixels it is given or take them
                PixelBuffer pixels = source->Pixels;
                Palette source_palette = source->Palette;
                auto image = std::make_unique<agsn_image>();
                HError err = ConvertSpriteForGame(pixels, &source_palette, image->Pixels, colors, &rooms, sprite);
                if (!err)
                    throw Error(AGSN_E_UNSUPPORTED, "The image cannot be converted for the game: %s",
                                err->FullMessage().GetCStr());
                image->SourceFormat = image->Pixels.GetFormat();
                if (PixelFormatIndexed(image->Pixels.GetFormat()))
                {
                    // The palette with which the game draws the sprite
                    if (room_palette)
                        MergePalettes(image->Palette, colors.Palette, *rooms[0], colors.PalUses);
                    else
                        image->Palette = colors.Palette;
                }
                return image.release();
            });
    }

} // extern "C"
