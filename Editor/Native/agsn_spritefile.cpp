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
#include <memory>
#include <vector>

#include "agsn_internal.h"
#include "gfx/gfx_def.h"
#include "gfx/sprite_file.h"
#include "util/file.h"
#include "util/stream.h"

namespace File = AGS::Common::File;
using AGS::Common::Error;
using AGS::Common::GraphicResolution;
using AGS::Common::HError;
using AGS::Common::PixelBuffer;
using AGS::Common::PixelFormat;
using AGS::Common::PixelFormatName;
using AGS::Common::SaveSpriteIndex;
using AGS::Common::SpriteCompression;
using AGS::Common::SpriteDatHeader;
using AGS::Common::SpriteFile;
using AGS::Common::SpriteFileWriter;
using AGS::Common::Stream;
using AGS::Common::kNumSprCompressTypes;
using AGS::Common::kPxFmt_A8R8G8B8;
using AGS::Common::kPxFmt_Indexed8;
using AGS::Common::kPxFmt_R5G6B5;
using AGS::Common::kSprCompress_None;
using AGS::Common::kSprStore_None;
using AGS::Common::kSprStore_OptimizeForSize;
using AgsNative::GuardHandle;
using AgsNative::GuardResult;
using AgsNative::GuardVoid;
using AgsNative::PixelFormatFromApi;
using AgsNative::PixelFormatToApi;
using AgsNative::PixelsFromApi;
using AgsNative::Require;

struct agsn_sprite_file
{
    // SpriteFile's lookups are not const, though they change nothing
    mutable SpriteFile File;
    // Each slot's size and color depth, from the index or the slots' headers
    std::vector<GraphicResolution> Metrics;
};

struct agsn_sprite_writer
{
    std::unique_ptr<SpriteFileWriter> Writer;
    // The writer's output, which it owns until it finishes
    Stream *Out = nullptr;
    bool Finished = false;
};

namespace
{

const agsn_sprite_file &RequireFile(const agsn_sprite_file *file)
{
    Require(file != nullptr, "No sprite file.");
    return *file;
}

agsn_sprite_writer &RequireWriter(agsn_sprite_writer *writer)
{
    Require(writer != nullptr, "No sprite writer.");
    if (writer->Finished)
        throw Error(AGSN_E_INVALID_ARG, "The sprite file is finished: no slot can be written.");
    return *writer;
}

// The stream keeps the error of a failed write until it is asked
void RequireWritten(const agsn_sprite_writer &writer)
{
    if (writer.Out->GetError())
        throw Error(AGSN_E_IO, "The sprite file could not be written.");
}

} // namespace

extern "C"
{
    AGSN_API agsn_sprite_file *agsn_spritefile_open(const char *sprite_path, const char *index_path)
    {
        return GuardHandle(
            [=]() -> agsn_sprite_file *
            {
                Require(sprite_path != nullptr, "No sprite file path.");
                auto in = File::OpenFileReadDenyWrite(sprite_path);
                if (!in)
                    throw Error(AGSN_E_IO, "The sprite file '%s' cannot be opened.", sprite_path);
                // An index that is missing or does not match the file is no error: the slots' headers are read instead
                std::unique_ptr<Stream> index = index_path ? File::OpenFileRead(index_path) : nullptr;
                auto file = std::make_unique<agsn_sprite_file>();
                HError err = file->File.OpenFile(std::move(in), std::move(index), file->Metrics);
                if (!err)
                    throw Error(AGSN_E_FORMAT, "The sprite file '%s' cannot be read: %s", sprite_path,
                                err->FullMessage().GetCStr());
                return file.release();
            });
    }

    AGSN_API void agsn_spritefile_close(agsn_sprite_file *file)
    {
        GuardVoid([file] { delete file; });
    }

    AGSN_API int32_t agsn_spritefile_get_topmost(const agsn_sprite_file *file)
    {
        return GuardResult([file] { return static_cast<int>(RequireFile(file).File.GetTopmostSprite()); });
    }

    AGSN_API int32_t agsn_spritefile_get_count(const agsn_sprite_file *file)
    {
        return GuardResult([file] { return static_cast<int>(RequireFile(file).File.GetSpriteCount()); });
    }

    AGSN_API int32_t agsn_spritefile_get_store_flags(const agsn_sprite_file *file)
    {
        return GuardResult([file] { return RequireFile(file).File.GetStoreFlags(); });
    }

    AGSN_API int32_t agsn_spritefile_get_compression(const agsn_sprite_file *file)
    {
        return GuardResult([file] { return static_cast<int>(RequireFile(file).File.GetSpriteCompression()); });
    }

    AGSN_API int agsn_spritefile_get_info(const agsn_sprite_file *file, int32_t index, agsn_sprite_info *info)
    {
        return GuardResult(
            [=]
            {
                const agsn_sprite_file &sprites = RequireFile(file);
                Require(index >= 0, "A slot number is not negative.");
                Require(info != nullptr, "No info.");
                *info = {};
                if (sprites.File.DoesSpriteExist(index) && static_cast<size_t>(index) < sprites.Metrics.size())
                {
                    const GraphicResolution &metrics = sprites.Metrics[index];
                    info->exists = 1;
                    info->width = metrics.Width;
                    info->height = metrics.Height;
                    info->bytes_per_pixel = metrics.ColorDepth / 8;
                }
                return AGSN_OK;
            });
    }

    AGSN_API agsn_image *agsn_spritefile_load(agsn_sprite_file *file, int32_t index)
    {
        return GuardHandle(
            [=]() -> agsn_image *
            {
                const agsn_sprite_file &sprites = RequireFile(file);
                Require(index >= 0, "A slot number is not negative.");
                if (!sprites.File.DoesSpriteExist(index))
                    return nullptr; // an empty slot, or one past the topmost: no error
                auto image = std::make_unique<agsn_image>();
                HError err = sprites.File.LoadSprite(index, image->Pixels);
                if (!err)
                    throw Error(AGSN_E_FORMAT, "Sprite %d cannot be read: %s", index, err->FullMessage().GetCStr());
                if (!image->Pixels)
                    return nullptr;
                if (PixelFormatToApi(image->Pixels.GetFormat()) == AGSN_PXFMT_UNDEFINED)
                    throw Error(AGSN_E_UNSUPPORTED, "Sprite %d has pixels of a format the library does not give (%s).",
                                index, PixelFormatName(image->Pixels.GetFormat()).GetCStr());
                image->SourceFormat = image->Pixels.GetFormat();
                return image.release();
            });
    }

    AGSN_API agsn_sprite_writer *agsn_spritewriter_create(const char *path, int32_t store_flags, int32_t compression)
    {
        return GuardHandle(
            [=]() -> agsn_sprite_writer *
            {
                Require(path != nullptr, "No path.");
                Require(store_flags == kSprStore_None || store_flags == kSprStore_OptimizeForSize,
                        "Unknown storage flags.");
                Require(compression >= kSprCompress_None && compression < kNumSprCompressTypes, "Unknown compression.");
                auto out = File::CreateFile(path);
                if (!out)
                    throw Error(AGSN_E_IO, "The sprite file '%s' cannot be created.", path);
                auto writer = std::make_unique<agsn_sprite_writer>();
                writer->Out = out.get();
                writer->Writer = std::make_unique<SpriteFileWriter>(std::move(out));
                writer->Writer->Begin(store_flags, static_cast<SpriteCompression>(compression));
                RequireWritten(*writer);
                return writer.release();
            });
    }

    AGSN_API int agsn_spritewriter_write_image(agsn_sprite_writer *writer, int32_t width, int32_t height,
                                               int32_t format, const uint8_t *pixels, size_t stride)
    {
        return GuardResult(
            [=]
            {
                agsn_sprite_writer &sprites = RequireWriter(writer);
                const PixelFormat pixel_format = PixelFormatFromApi(format);
                Require(pixel_format == kPxFmt_Indexed8 || pixel_format == kPxFmt_R5G6B5 ||
                            pixel_format == kPxFmt_A8R8G8B8,
                        "A sprite is written from INDEXED8, R5G6B5 or A8R8G8B8 pixels.");
                Require(width <= 0x7FFF && height <= 0x7FFF, "A sprite is at most 32767 pixels a side.");
                // The writer compresses the rows as one block: they must follow each other without a gap
                const PixelBuffer buffer = PixelsFromApi(width, height, pixel_format, pixels, stride);
                sprites.Writer->WriteBitmap(buffer);
                RequireWritten(sprites);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_spritewriter_write_empty(agsn_sprite_writer *writer)
    {
        return GuardResult(
            [=]
            {
                agsn_sprite_writer &sprites = RequireWriter(writer);
                sprites.Writer->WriteEmptySlot();
                RequireWritten(sprites);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_spritewriter_copy_from(agsn_sprite_writer *writer, agsn_sprite_file *source, int32_t index)
    {
        return GuardResult(
            [=]
            {
                agsn_sprite_writer &sprites = RequireWriter(writer);
                const agsn_sprite_file &from = RequireFile(source);
                Require(index >= 0, "A slot number is not negative.");
                SpriteDatHeader header;
                std::vector<uint8_t> data;
                if (index <= from.File.GetTopmostSprite())
                {
                    HError err = from.File.LoadRawData(index, header, data);
                    if (!err)
                        throw Error(AGSN_E_FORMAT, "Sprite %d cannot be read: %s", index, err->FullMessage().GetCStr());
                }
                if (header.BPP == 0)
                    sprites.Writer->WriteEmptySlot();
                else
                    sprites.Writer->WriteRawData(header, data);
                RequireWritten(sprites);
                return AGSN_OK;
            });
    }

    AGSN_API int agsn_spritewriter_finish(agsn_sprite_writer *writer, const char *index_path)
    {
        return GuardResult(
            [=]
            {
                agsn_sprite_writer &sprites = RequireWriter(writer);
                RequireWritten(sprites);
                const bool written = sprites.Writer->Finalize();
                sprites.Out = nullptr;
                sprites.Finished = true;
                // The caller may put this file in place of another: one that the last flush failed to end is no file
                if (!written)
                    throw Error(AGSN_E_IO, "The sprite file could not be written to its end (is the disk full?).");
                if (index_path)
                {
                    HError err = SaveSpriteIndex(index_path, sprites.Writer->GetIndex());
                    if (!err)
                        throw Error(AGSN_E_IO, "The sprite index '%s' cannot be written: %s", index_path,
                                    err->FullMessage().GetCStr());
                }
                return AGSN_OK;
            });
    }

    AGSN_API void agsn_spritewriter_free(agsn_sprite_writer *writer)
    {
        GuardVoid([writer] { delete writer; });
    }

} // extern "C"
