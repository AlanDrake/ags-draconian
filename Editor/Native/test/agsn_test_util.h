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
// What the tests of ags_editor_native share: owners of the library's handles, and files in the working folder.
// The tests use the library's interface only, as the editors do.
//
//=============================================================================
#pragma once

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "ags_editor_native.h"

namespace AgsnTest
{

struct ImageFree
{
    void operator()(agsn_image *image) const { agsn_image_free(image); }
};
struct SpriteFileClose
{
    void operator()(agsn_sprite_file *file) const { agsn_spritefile_close(file); }
};
struct SpriteWriterFree
{
    void operator()(agsn_sprite_writer *writer) const { agsn_spritewriter_free(writer); }
};
using Image = std::unique_ptr<agsn_image, ImageFree>;
using SpriteFile = std::unique_ptr<agsn_sprite_file, SpriteFileClose>;
using SpriteWriter = std::unique_ptr<agsn_sprite_writer, SpriteWriterFree>;

// A file of the working folder that is deleted when the test ends; the name says which test made it
class TempFile
{
public:
    explicit TempFile(const std::string &name) : _path("agsn_test_" + name) { std::remove(_path.c_str()); }
    ~TempFile() { std::remove(_path.c_str()); }
    TempFile(const TempFile &) = delete;
    TempFile &operator=(const TempFile &) = delete;
    const char *Path() const { return _path.c_str(); }

private:
    std::string _path;
};

inline std::vector<uint8_t> ReadBytes(const char *path)
{
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

inline void WriteBytes(const char *path, const std::vector<uint8_t> &bytes)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// The pixels of an image, rows without a gap
inline std::vector<uint8_t> PixelsOf(const agsn_image *image, int bytes_per_row)
{
    agsn_image_info info{};
    agsn_image_get_info(image, &info);
    std::vector<uint8_t> pixels(static_cast<size_t>(bytes_per_row) * info.height);
    agsn_image_copy_pixels(image, pixels.data(), pixels.size(), bytes_per_row);
    return pixels;
}

// The image as A8R8G8B8, one uint32_t a pixel
inline std::vector<uint32_t> ArgbOf(const agsn_image *image, const agsn_rgba *palette = nullptr)
{
    agsn_image_info info{};
    agsn_image_get_info(image, &info);
    std::vector<uint32_t> pixels(static_cast<size_t>(info.width) * info.height);
    agsn_image_copy_argb(image, palette, reinterpret_cast<uint8_t *>(pixels.data()), pixels.size() * 4,
                         static_cast<size_t>(info.width) * 4);
    return pixels;
}

} // namespace AgsnTest
