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
#pragma once

#include <functional>
#include <vector>

#include "data/asset.h"
#include "data/multifilelib.h"
#include "util/error.h"
#include "util/stream.h"
#include "util/string_types.h"

namespace AGS
{
namespace DataUtil
{
using AGS::Common::AssetInfo;
using AGS::Common::AssetLibInfo;
using AGS::Common::HError;
using AGS::Common::Stream;
using AGS::Common::String;
using AGS::Common::StringIMap;

// lib_dir is the directory where the library parts are located.
// If an asset name contains directories, they are created as subdirectories of dst_dir.
HError ExportFromLibrary(const AssetLibInfo &lib, const String &lib_dir, const String &dst_dir);
HError ExportFromLibrary(const AssetLibInfo &lib, const String &lib_dir, const String &dst_dir,
                         const std::function<bool(const String &)> &asset_filter);
// The paths are relative to asset_dir
HError MakeListOfFiles(std::vector<String> &files, const String &asset_dir, bool do_subdirs);
// The asset-names will only contain directories if their input files are located in the nested subdirs inside the root dir.
void MakeAssetMapFromFileList(StringIMap &asset_map, const std::vector<String> &files, const String &asset_dir);
// part_size limits each library partition, in bytes.
// append_first tells that the very first lib file is going to be
// appended to an existing file (makes a difference if part_size != 0).
HError MakeAssetLib(AssetLibInfo &lib, const String &lib_basefile, const StringIMap &asset_map, soff_t part_size = 0,
                    bool append_first = false);
// Recalculates asset offsets and stores in lib as it goes.
HError WriteLibraryFile(AssetLibInfo &lib, const StringIMap &asset_map, const String &lib_filename,
                        Common::MFLUtil::MFLVersion lib_version, int lib_index, bool append, bool verbose);
// Recalculates asset offsets and stores in lib as it goes.
HError WriteLibrary(AssetLibInfo &lib, const StringIMap &asset_map, const String &dst_dir,
                    Common::MFLUtil::MFLVersion lib_version, bool append_first, bool verbose);
// Compares the read table of contents with compare_lib, unless it is null.
HError TestLibraryFile(const String &lib_file, const AssetLibInfo *compare_lib);

// Compares the names case-insensitively
struct AssetInfoComparator
{
    const String Name;
    AssetInfoComparator(const String &name) : Name(name) {}
    bool operator()(const AssetInfo &info) const { return info.FileName.CompareNoCase(Name) == 0; }
};

} // namespace DataUtil
} // namespace AGS
